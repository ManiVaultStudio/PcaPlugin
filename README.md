# PCA Plugin  [![Actions Status](https://github.com/ManiVaultStudio/PcaPlugin/actions/workflows/build.yml/badge.svg?branch=main)](https://github.com/ManiVaultStudio/PcaPlugin/actions)

[Principal components analysis](https://en.wikipedia.org/wiki/Principal_component_analysis) plugin for the [ManiVault](https://github.com/ManiVaultStudio/core) visual analytics framework.

<p align="middle">
  <img src="https://github.com/ManiVaultStudio/PcaPlugin/assets/58806453/91310fdd-641c-44b4-855b-8c3fea814eb1" align="middle" width="20%" />
  <img src="https://github.com/ManiVaultStudio/PcaPlugin/assets/58806453/b22676ca-9e2b-4932-87da-ef2d7f3efc67" align="middle" width="51%" /> </br>
  Settings UI (left) and several PCA components of <a href="https://yann.lecun.com/exdb/mnist/">MNIST</a> (right: 1&2, 3&4, 5&6)
</p>
<!-- PCA and t-SNE screenshot: 58806453/f9f19920-f1a4-41be-9ce4-ff8239aa6c3b -->

Clone the repo: 
```
git clone https://github.com/ManiVaultStudio/PcaPlugin.git
```
[Eigen](https://gitlab.com/libeigen/eigen) is automatically downloaded during the cmake configuration. 


## Settings
- Preprocessing:
  - By default, the plugin internally centers the data so that each dimension/channel has zero mean.
  - Optional normalization steps before this centering: [Mean normalization](https://en.wikipedia.org/wiki/Feature_scaling#Mean_normalization) and [Rescaling (min-max normalization)](https://en.wikipedia.org/wiki/Feature_scaling#Rescaling_(min-max_normalization)).
- PCA computation algorithms (implemented with [Eigen](https://gitlab.com/libeigen/eigen/)):
  - Explicitly computing the [eigenvectors of the covariance matrix](https://en.wikipedia.org/wiki/Principal_component_analysis#Covariances)
  - [Singular value decomposition](https://en.wikipedia.org/wiki/Principal_component_analysis#Singular_value_decomposition)
- Number of components:
  - Defaults to two

## Explained variance in C++

To keep enough components to explain 95% of the variance, pass a target
ratio to `math::pca` in `src/PCA.h`. This option is available in the C++
API. The plugin settings still use a fixed component count.

```cpp
size_t count = 2;
std::vector<float> scores;
std::vector<math::ComponentVariance> stats;
math::pca(data, num_dims, scores, count, math::PCA_ALG::SVD,
          math::DATA_NORM::NONE, true, &stats, 0.95);
```

On success, `count` is the number of columns in the projected data.
`stats[i].variance` is the sample variance of component `i` after the
chosen preprocessing. Its `ratio` uses the total variance of **all**
components, including those omitted from the output. Omit the target
to request a fixed count and still collect these statistics. For
constant input, the ratios are zero and a positive target retains
one zero-valued component.

## Testing
You can perform unit tests. Set the cmake variable `MV_PCA_UNIT_TESTS` to build tests. To build the testing project, you'll need to install some further dependencies and create ground truth data; see `test/README.md`.
