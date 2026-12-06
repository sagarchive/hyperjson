| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI | IQR | Outliers | Pairs | Verdict |
| --- | --- | ---: | ---: | ---: | --- | --- | ---: | ---: | --- |
| scalar | parse:canada.json | 2.21 | 1.20 | 0.543x | [0.541, 0.544] | [0.540, 0.545] | 11 | 93 | lose |
| scalar | parse:citm_catalog.json | 5.49 | 2.12 | 0.386x | [0.385, 0.386] | [0.384, 0.388] | 5 | 93 | lose |
| scalar | parse:github_events.json | 5.29 | 2.22 | 0.420x | [0.419, 0.420] | [0.418, 0.422] | 5 | 93 | lose |
| scalar | parse:gsoc-2018.json | 5.32 | 2.40 | 0.451x | [0.449, 0.454] | [0.446, 0.459] | 7 | 93 | lose |
| scalar | parse:mesh.json | 1.94 | 1.11 | 0.576x | [0.573, 0.579] | [0.567, 0.588] | 5 | 93 | lose |
| scalar | parse:records.json | 2.88 | 1.38 | 0.478x | [0.475, 0.480] | [0.471, 0.485] | 3 | 93 | lose |
| scalar | parse:strings_escape_heavy.json | 0.31 | 0.59 | 1.896x | [1.887, 1.911] | [1.874, 1.925] | 0 | 93 | win |
| scalar | parse:tiny_objects.json | 2.42 | 1.14 | 0.469x | [0.467, 0.471] | [0.463, 0.477] | 12 | 93 | lose |
| scalar | parse:twitter.json | 5.16 | 1.89 | 0.368x | [0.367, 0.369] | [0.365, 0.371] | 4 | 93 | lose |
| scalar | parse:update-center.json | 4.40 | 2.11 | 0.479x | [0.478, 0.480] | [0.476, 0.485] | 7 | 93 | lose |
| scalar | serde:user_records_10MB | 2.54 | 1.38 | 0.541x | [0.535, 0.548] | [0.528, 0.558] | 12 | 93 | lose |
| scalar | write:canada.json | 1.65 | 1.38 | 0.833x | [0.832, 0.835] | [0.829, 0.839] | 2 | 93 | lose |
| scalar | write:citm_catalog.json | 18.14 | 16.64 | 0.917x | [0.915, 0.919] | [0.911, 0.923] | 14 | 93 | lose |
| scalar | write:github_events.json | 10.22 | 10.12 | 0.992x | [0.989, 0.995] | [0.984, 0.999] | 5 | 93 | lose |
| scalar | write:gsoc-2018.json | 6.90 | 4.21 | 0.612x | [0.610, 0.614] | [0.608, 0.617] | 9 | 93 | lose |
| scalar | write:mesh.json | 2.22 | 1.79 | 0.807x | [0.805, 0.810] | [0.801, 0.814] | 5 | 93 | lose |
| scalar | write:records.json | 4.33 | 3.30 | 0.763x | [0.761, 0.764] | [0.758, 0.767] | 3 | 93 | lose |
| scalar | write:strings_escape_heavy.json | 0.37 | 0.43 | 1.171x | [1.163, 1.178] | [1.156, 1.186] | 6 | 93 | win |
| scalar | write:tiny_objects.json | 3.01 | 2.71 | 0.897x | [0.892, 0.900] | [0.886, 0.912] | 14 | 93 | lose |
| scalar | write:twitter.json | 9.46 | 10.14 | 1.070x | [1.069, 1.076] | [1.064, 1.081] | 7 | 93 | win |
| scalar | write:update-center.json | 7.50 | 8.46 | 1.130x | [1.126, 1.135] | [1.116, 1.139] | 6 | 93 | win |
| simd | parse:canada.json | 2.23 | 2.25 | 1.007x | [1.005, 1.008] | [1.002, 1.011] | 6 | 93 | win |
| simd | parse:citm_catalog.json | 5.53 | 5.51 | 0.997x | [0.994, 0.999] | [0.988, 1.001] | 9 | 93 | lose |
| simd | parse:github_events.json | 5.29 | 6.17 | 1.166x | [1.164, 1.168] | [1.160, 1.173] | 3 | 93 | win |
| simd | parse:gsoc-2018.json | 5.32 | 7.67 | 1.440x | [1.431, 1.453] | [1.408, 1.473] | 4 | 93 | win |
| simd | parse:mesh.json | 1.98 | 1.91 | 0.966x | [0.965, 0.969] | [0.961, 0.974] | 9 | 93 | lose |
| simd | parse:records.json | 2.87 | 2.21 | 0.770x | [0.767, 0.773] | [0.759, 0.779] | 12 | 93 | lose |
| simd | parse:strings_escape_heavy.json | 0.31 | 1.13 | 3.646x | [3.630, 3.657] | [3.593, 3.677] | 7 | 93 | win |
| simd | parse:tiny_objects.json | 2.29 | 1.73 | 0.755x | [0.750, 0.760] | [0.737, 0.767] | 4 | 93 | lose |
| simd | parse:twitter.json | 5.17 | 5.25 | 1.014x | [1.013, 1.017] | [1.009, 1.021] | 10 | 93 | win |
| simd | parse:update-center.json | 4.41 | 4.85 | 1.098x | [1.095, 1.101] | [1.089, 1.106] | 14 | 93 | win |
| simd | serde:user_records_10MB | 2.49 | 2.21 | 0.895x | [0.886, 0.903] | [0.874, 0.910] | 8 | 93 | lose |
| simd | write:canada.json | 1.65 | 1.56 | 0.951x | [0.950, 0.953] | [0.946, 0.958] | 2 | 93 | lose |
| simd | write:citm_catalog.json | 18.11 | 16.66 | 0.921x | [0.918, 0.923] | [0.914, 0.928] | 20 | 93 | lose |
| simd | write:github_events.json | 10.19 | 12.18 | 1.195x | [1.194, 1.198] | [1.188, 1.204] | 5 | 93 | win |
| simd | write:gsoc-2018.json | 6.88 | 13.71 | 1.993x | [1.984, 2.007] | [1.960, 2.017] | 6 | 93 | win |
| simd | write:mesh.json | 2.19 | 2.02 | 0.924x | [0.922, 0.926] | [0.919, 0.930] | 9 | 93 | lose |
| simd | write:records.json | 4.35 | 3.36 | 0.773x | [0.771, 0.775] | [0.769, 0.777] | 5 | 93 | lose |
| simd | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.463x | [1.460, 1.468] | [1.453, 1.474] | 6 | 93 | win |
| simd | write:tiny_objects.json | 2.81 | 2.69 | 0.942x | [0.938, 0.949] | [0.932, 0.971] | 13 | 93 | lose |
| simd | write:twitter.json | 9.53 | 11.62 | 1.218x | [1.215, 1.221] | [1.211, 1.228] | 3 | 93 | win |
| simd | write:update-center.json | 7.43 | 10.24 | 1.378x | [1.374, 1.386] | [1.362, 1.395] | 7 | 93 | win |

Geometric mean of ratios, scalar (supplementary only): 0.683x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.125x over 21 workloads
