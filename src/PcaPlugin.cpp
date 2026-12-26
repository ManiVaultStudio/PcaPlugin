#include "PcaPlugin.h"

#include "PCA.h"
#include <ManiVaultStudio/StreamedPointData.h>

#include <util/Serialization.h>

#include <PointData/PointData.h>

#include <algorithm>
#include <cstdint>
#include <iostream>
#include <ostream>
#include <stdexcept>
#include <utility>

Q_PLUGIN_METADATA(IID "studio.manivault.PCAPlugin")

using namespace mv;
using namespace mv::plugin;

/// ////////////////// ///
/// SETTING CONVERSION ///
/// ////////////////// ///

static math::PCA_ALG getPcaAlgorithm(size_t index) {
    math::PCA_ALG alg = math::PCA_ALG::COV;

    switch (index)
    {
    case 0:
        alg = math::PCA_ALG::COV;
        break;
    case 1:
        alg = math::PCA_ALG::SVD;
        break;
    }

    return alg;
}

static std::ostream& operator<<(std::ostream& o, math::PCA_ALG alg)
{

    if(alg == math::PCA_ALG::COV)
        return o << "COV";
    if (alg == math::PCA_ALG::SVD)
        return o << "SVD";

    return o;
}

static math::DATA_NORM getDataNorm(size_t index) {
    math::DATA_NORM norm = math::DATA_NORM::NONE;

    switch (index)
    {
    case 0:
        norm = math::DATA_NORM::NONE;
        break;
    case 1:
        norm = math::DATA_NORM::MEAN;
        break;
    case 2:
        norm = math::DATA_NORM::MINMAX;
        break;
    }

    return norm;

}

static std::ostream& operator<<(std::ostream& o, math::DATA_NORM norm)
{

    if (norm == math::DATA_NORM::NONE)
        return o << "NONE";
    if (norm == math::DATA_NORM::MEAN)
        return o << "MEAN";
    if (norm == math::DATA_NORM::MINMAX)
        return o << "MINMAX";

    return o;
}


/// ////////// ///
/// PCA WORKER ///
/// ////////// ///
PCAWorker::PCAWorker(std::function<void(size_t, size_t, float*)> load_block, size_t num_rows, size_t num_dims, size_t num_comps, math::PCA_ALG algorithm, math::DATA_NORM norm, bool std_orient) :
    _load_block(std::move(load_block)),
    _num_rows(num_rows),
    _num_dims(num_dims),
    _num_comps(num_comps), 
    _std_orient(std_orient),
    _algorithm(algorithm),
    _norm(norm)
{
}

void PCAWorker::compute() {
    bool pca_success = false;

    try {
        utils::timer([&]() {
            pca_success = math::pcaStream(_load_block, _num_rows, _num_dims, _pca_out, _num_comps, _algorithm, _norm, _std_orient);
        }, "PCA computation time (ms)");
    } catch (const std::exception& error) {
        std::cerr << "PCA computation failed: " << error.what() << std::endl;
        _pca_out.clear();
        pca_success = false;
    }

    emit resultReady(pca_success);
}


/// ////// ///
/// PLUGIN ///
/// ////// ///

PCAPlugin::PCAPlugin(const PluginFactory* factory) :
    AnalysisPlugin(factory),
    _settingsAction(this),
    _dimensionSelectionAction(this),
    _pcaWorker(nullptr),
    _workerThread()
{
    setSerializationName("PCAPlugin");
}

PCAPlugin::~PCAPlugin()
{
    _workerThread.requestInterruption();
    _workerThread.quit();
    _workerThread.wait();

    // The dataset can outlive its analysis when the plugin manager resets first.
    for (auto& output : getOutputDatasets()) {
        if (output.isValid() && output->getAnalysis() == this)
            output->setAnalysis(nullptr);
    }
}

void PCAPlugin::init()
{
    const auto inputDataset = getInputDataset<Points>();

    // Create output dataset (a points dataset which is derived from the input points dataset) and set the output dataset
    if (!outputDataInit())
    {
        qDebug() << "PCAPlugin::create new derived data";
        auto newOutput = Dataset<Points>(mv::data().createDerivedDataset("PCA", inputDataset, inputDataset));
        setOutputDataset(newOutput);

        // Set initial data (default 2 dimensions, all points at (0,0) )
        std::vector<float> initialData;
        const size_t numInitialDataDimensions = 2;
        const auto numPoints = inputDataset->getNumPoints();
        initialData.resize(numInitialDataDimensions * numPoints);
        newOutput->setData(initialData.data(), numPoints, numInitialDataDimensions);
        events().notifyDatasetDataChanged(newOutput);
    }

    auto outputDataset = getOutputDataset<Points>();

    // Set maximum number of PCA components in GUI
    _settingsAction.getNumberOfComponents().setMaximum(inputDataset->getNumDimensions());

    // Add the settings action to the output dataset GUI
    outputDataset->addAction(_settingsAction);
    outputDataset->addAction(_dimensionSelectionAction);
    
    // Add input dataset to the dimension selection action
    _dimensionSelectionAction.getPickerAction().setPointsDataset(inputDataset);

    // Automatically focus on the PCA action
    outputDataset->getDataHierarchyItem().select();
    
    if (inputDataset->getNumPoints() > static_cast<uint32_t>(std::numeric_limits<int32_t>::max()))
    {
        std::cerr << "PCA: can only handle data with up to std::numeric_limits<int32_t>::max() points" << std::endl;
        _settingsAction.getStartAnalysisAction().setDisabled(true);
    }

    // Start the analysis when the user clicks the start analysis push button
    connect(&_settingsAction.getStartAnalysisAction(), &mv::gui::TriggerAction::triggered, this, &PCAPlugin::computePCA);

    // Publish a copy of the output data set
    connect(&_settingsAction.getPublishNewDataAction(), &mv::gui::TriggerAction::triggered, this, &PCAPlugin::publishCopy);

    // Update dimension selection with new data
    connect(&inputDataset, &Dataset<Points>::dataChanged, this, [this, inputDataset]() {
        _dimensionSelectionAction.getPickerAction().setPointsDataset(inputDataset);
        });
}

void PCAPlugin::computePCA()
{
    if (_workerThread.isRunning())
        return;

    std::cout << "PCA Plugin: Setting up..." << std::endl;

    const auto inputDataset = getInputDataset<Points>();
    const auto enabledDimensions = _dimensionSelectionAction.getPickerAction().getEnabledDimensions();
    if (!inputDataset.isValid() || enabledDimensions.size() != inputDataset->getNumDimensions())
        return;

    // Disable actions during analysis
    _settingsAction.getStartAnalysisAction().setEnabled(false);

    auto& task = getOutputDataset()->getTask();

    // Set the task name and description
    task.setName("PCA");
    task.setRunning();
    task.setDescription("Computing...");

    // Get data 
    std::vector<unsigned int> dimensionIndices;
    for (uint32_t i = 0; i < inputDataset->getNumDimensions(); ++i)
        if (enabledDimensions[i])
            dimensionIndices.push_back(i);
    const auto numRows = inputDataset->isFull() ? inputDataset->getNumPoints() : inputDataset->indices.size();
    const auto numDimensions = dimensionIndices.size();
    auto loadBlock = [inputDataset, dimensionIndices, block = std::vector<float>{}](
        const size_t firstRow, const size_t rowCount, float* output) mutable {
        if (QThread::currentThread()->isInterruptionRequested())
            throw std::runtime_error("PCA interrupted during shutdown");
        mv::streamed_point_data::copyRangeForDimensions(inputDataset, block, firstRow, rowCount, dimensionIndices);
        std::copy(block.begin(), block.end(), output);
    };
    size_t num_comps = _settingsAction.getNumberOfComponents().getValue();

    // Get settings
    math::PCA_ALG alg = getPcaAlgorithm(_settingsAction.getPcaAlgorithmAction().getCurrentIndex());
    math::DATA_NORM norm = getDataNorm(_settingsAction.getDataNormAction().getCurrentIndex());
    bool stdOrientation = _settingsAction.getStdAxisOrientation().isChecked();

    // Compute in different thread
    _pcaWorker = new PCAWorker(std::move(loadBlock), numRows, numDimensions, num_comps, alg, norm, stdOrientation);
    _pcaWorker->moveToThread(&_workerThread);
    connect(&_workerThread, &QThread::finished, _pcaWorker, &QObject::deleteLater);

    // setup pca computation 
    connect(this, &PCAPlugin::startPCA, _pcaWorker, &PCAWorker::compute);               

    // get results from PCA
    connect(_pcaWorker, &PCAWorker::resultReady, this, [this, numRows](bool pca_success) {
        auto [pca_out, num_comps] = _pcaWorker->getResults();

        auto output = getOutputDataset<Points>();
        const auto input = getInputDataset<Points>();
        if (output.isValid()) {
            auto& task = output->getTask();
            pca_success = pca_success && input.isValid() && input->getNumPoints() == numRows &&
                num_comps > 0 && pca_out.size() / num_comps == numRows && pca_out.size() % num_comps == 0;
            if (pca_success) {
                setPCADataInCore(output, pca_out, num_comps);
                task.setFinished();
            } else {
                task.setAborted();
                task.setProgressDescription("Computation failed");
            }
        }

        _workerThread.quit();
        _workerThread.wait();

        // Enabled action again
        _settingsAction.getStartAnalysisAction().setEnabled(true);

        // Enable users to copy the output to a new data set entry
        _settingsAction.getPublishNewDataAction().setEnabled(pca_success && output.isValid());

        std::cout << "PCA Plugin: Finished." << std::endl;
        });

    std::cout << "PCA Plugin: Starting computing PCA transformation with " << num_comps << " components (settings: alg " << alg << ", norm " << norm << ")" << std::endl;

    // start thread and worker
    _workerThread.start();
    emit startPCA();
}

void PCAPlugin::setPCADataInCore(mv::Dataset<Points> coreDataset, const std::vector<float>& data, size_t num_components)
{
    coreDataset->setData(data.data(), getInputDataset<Points>()->getNumPoints(), num_components);
    events().notifyDatasetDataChanged(coreDataset);
}

void PCAPlugin::publishCopy()
{
    std::cout << "PCA Plugin: Publish a copy of the output dataset." << std::endl;

    const auto output = getOutputDataset<Points>();
    if (!output.isValid() || output->getNumDimensions() == 0)
        return;

    try {
        // The input dimension picker does not describe the PCA components.
        const auto rows = output->getNumPoints();
        const auto components = output->getNumDimensions();
        std::vector<float> data;
        mv::streamed_point_data::copyRows(output, data, 0, rows);

        Dataset<Points> copyDataset(mv::data().createDataset("Points", "PCA (copy)", getInputDataset()));
        copyDataset->setData(data.data(), rows, components);
        events().notifyDatasetDataChanged(copyDataset);
    } catch (const std::exception& error) {
        qWarning() << "Unable to publish PCA copy:" << error.what();
    }
}

void PCAPlugin::fromVariantMap(const QVariantMap& variantMap)
{
    AnalysisPlugin::fromVariantMap(variantMap);

    mv::util::variantMapMustContain(variantMap, "PcaSettings");
    mv::util::variantMapMustContain(variantMap, "DimensionSelectionAction");

    _settingsAction.fromParentVariantMap(variantMap);
    _dimensionSelectionAction.fromParentVariantMap(variantMap);
}

QVariantMap PCAPlugin::toVariantMap() const
{
    QVariantMap variantMap = AnalysisPlugin::toVariantMap();

    _settingsAction.insertIntoVariantMap(variantMap);
    _dimensionSelectionAction.insertIntoVariantMap(variantMap);

    return variantMap;
}

/// ////////////// ///
/// PLUGIN FACTORY ///
/// ////////////// ///

PCAPluginFactory::PCAPluginFactory()
{
    setIconByName("braille");
}

AnalysisPlugin* PCAPluginFactory::produce()
{
    // Return a new instance of the example analysis plugin
    return new PCAPlugin(this);
}

PluginTriggerActions PCAPluginFactory::getPluginTriggerActions(const mv::Datasets& datasets) const
{
    PluginTriggerActions pluginTriggerActions;

    const auto getPluginInstance = [this](const Dataset<Points>& dataset) -> PCAPlugin* {
        return dynamic_cast<PCAPlugin*>(plugins().requestPlugin(getKind(), { dataset }));
    };

    if (PluginFactory::areAllDatasetsOfTheSameType(datasets, PointType)) {
        if (datasets.count() >= 1) {
            auto pluginTriggerAction = new PluginTriggerAction(const_cast<PCAPluginFactory*>(this), this, "PCA", "Perform a principle component analysis on the selected datasets", icon(), [this, getPluginInstance, datasets]([[maybe_unused]] PluginTriggerAction& pluginTriggerAction) -> void {
                for (const auto& dataset : datasets)
                    getPluginInstance(dataset);
                });

            pluginTriggerActions << pluginTriggerAction;
        }
    }

    return pluginTriggerActions;
}
