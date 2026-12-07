| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |
| scalar | parse:canada.json | 2.01 | 1.08 | 0.537x | [0.536, 0.538] | 0.533..0.540 | [0.537, 0.538] | 35 | 20 x 31 | lose | no |
| scalar | parse:citm_catalog.json | 4.76 | 1.82 | 0.383x | [0.382, 0.384] | 0.380..0.385 | [0.382, 0.383] | 43 | 20 x 31 | lose | no |
| scalar | parse:github_events.json | 4.92 | 2.07 | 0.421x | [0.421, 0.422] | 0.416..0.425 | [0.421, 0.421] | 83 | 20 x 31 | lose | no |
| scalar | parse:gsoc-2018.json | 4.96 | 2.24 | 0.453x | [0.452, 0.454] | 0.450..0.456 | [0.453, 0.454] | 57 | 20 x 31 | lose | no |
| scalar | parse:mesh.json | 1.86 | 1.08 | 0.591x | [0.587, 0.595] | 0.567..0.607 | [0.590, 0.592] | 35 | 20 x 31 | lose | no |
| scalar | parse:records.json | 2.64 | 1.30 | 0.498x | [0.495, 0.503] | 0.487..0.512 | [0.497, 0.500] | 16 | 20 x 31 | lose | no |
| scalar | parse:strings_escape_heavy.json | 0.30 | 0.57 | 1.897x | [1.890, 1.902] | 1.877..1.920 | [1.893, 1.900] | 16 | 20 x 31 | win | yes |
| scalar | parse:tiny_objects.json | 2.07 | 0.98 | 0.471x | [0.468, 0.473] | 0.464..0.481 | [0.470, 0.471] | 71 | 20 x 31 | lose | no |
| scalar | parse:twitter.json | 4.89 | 1.79 | 0.369x | [0.367, 0.370] | 0.363..0.372 | [0.368, 0.369] | 60 | 20 x 31 | lose | no |
| scalar | parse:update-center.json | 3.98 | 1.91 | 0.482x | [0.480, 0.483] | 0.475..0.488 | [0.481, 0.483] | 52 | 20 x 31 | lose | no |
| scalar | serde:user_records_10MB | 2.30 | 1.38 | 0.598x | [0.593, 0.603] | 0.583..0.613 | [0.595, 0.602] | 56 | 20 x 31 | lose | no |
| scalar | write:canada.json | 1.53 | 1.29 | 0.839x | [0.837, 0.841] | 0.830..0.850 | [0.838, 0.840] | 44 | 20 x 31 | lose | no |
| scalar | write:citm_catalog.json | 15.71 | 16.37 | 1.042x | [1.040, 1.044] | 1.035..1.048 | [1.040, 1.043] | 134 | 20 x 31 | win | no |
| scalar | write:github_events.json | 9.45 | 11.61 | 1.230x | [1.226, 1.233] | 1.204..1.244 | [1.227, 1.232] | 59 | 20 x 31 | win | yes |
| scalar | write:gsoc-2018.json | 6.22 | 8.93 | 1.433x | [1.430, 1.436] | 1.422..1.444 | [1.431, 1.435] | 33 | 20 x 31 | win | yes |
| scalar | write:mesh.json | 2.12 | 1.73 | 0.813x | [0.812, 0.814] | 0.810..0.822 | [0.813, 0.814] | 83 | 20 x 31 | lose | no |
| scalar | write:records.json | 3.83 | 2.96 | 0.760x | [0.759, 0.761] | 0.757..0.773 | [0.760, 0.760] | 86 | 20 x 31 | lose | no |
| scalar | write:strings_escape_heavy.json | 0.36 | 0.57 | 1.589x | [1.583, 1.595] | 1.564..1.603 | [1.587, 1.592] | 33 | 20 x 31 | win | yes |
| scalar | write:tiny_objects.json | 2.37 | 2.64 | 1.112x | [1.109, 1.115] | 1.074..1.125 | [1.110, 1.114] | 128 | 20 x 31 | win | yes |
| scalar | write:twitter.json | 8.91 | 11.07 | 1.243x | [1.241, 1.245] | 1.233..1.253 | [1.242, 1.244] | 50 | 20 x 31 | win | yes |
| scalar | write:update-center.json | 6.74 | 8.79 | 1.303x | [1.301, 1.306] | 1.295..1.310 | [1.302, 1.305] | 78 | 20 x 31 | win | yes |
| simd | parse:canada.json | 2.01 | 1.97 | 0.981x | [0.980, 0.983] | 0.979..0.986 | [0.981, 0.982] | 67 | 20 x 31 | lose | no |
| simd | parse:citm_catalog.json | 4.53 | 4.50 | 0.996x | [0.992, 0.999] | 0.983..1.009 | [0.995, 0.997] | 73 | 20 x 31 | lose | no |
| simd | parse:github_events.json | 4.73 | 5.49 | 1.154x | [1.152, 1.157] | 1.146..1.177 | [1.153, 1.155] | 59 | 20 x 31 | win | yes |
| simd | parse:gsoc-2018.json | 4.79 | 6.84 | 1.417x | [1.411, 1.422] | 1.394..1.432 | [1.414, 1.421] | 50 | 20 x 31 | win | yes |
| simd | parse:mesh.json | 1.85 | 1.80 | 0.980x | [0.975, 0.987] | 0.963..0.996 | [0.979, 0.982] | 36 | 20 x 31 | lose | no |
| simd | parse:records.json | 2.60 | 2.25 | 0.861x | [0.852, 0.870] | 0.828..0.901 | [0.858, 0.864] | 56 | 20 x 31 | lose | no |
| simd | parse:strings_escape_heavy.json | 0.29 | 1.04 | 3.607x | [3.600, 3.615] | 3.585..3.642 | [3.602, 3.612] | 36 | 20 x 31 | win | yes |
| simd | parse:tiny_objects.json | 1.97 | 1.45 | 0.737x | [0.735, 0.739] | 0.729..0.749 | [0.736, 0.738] | 75 | 20 x 31 | lose | no |
| simd | parse:twitter.json | 4.82 | 4.86 | 1.000x | [0.991, 1.009] | 0.978..1.020 | [0.997, 1.002] | 5 | 20 x 31 | indistinguishable | no |
| simd | parse:update-center.json | 3.93 | 4.21 | 1.084x | [1.077, 1.091] | 1.060..1.099 | [1.081, 1.087] | 31 | 20 x 31 | win | yes |
| simd | serde:user_records_10MB | 2.29 | 2.17 | 0.934x | [0.925, 0.952] | 0.908..1.075 | [0.929, 0.940] | 87 | 20 x 31 | lose | no |
| simd | write:canada.json | 1.54 | 1.47 | 0.953x | [0.952, 0.955] | 0.947..0.962 | [0.953, 0.954] | 79 | 20 x 31 | lose | no |
| simd | write:citm_catalog.json | 15.72 | 16.25 | 1.034x | [1.033, 1.036] | 1.031..1.038 | [1.034, 1.035] | 71 | 20 x 31 | win | no |
| simd | write:github_events.json | 9.43 | 11.63 | 1.233x | [1.230, 1.236] | 1.219..1.244 | [1.231, 1.235] | 52 | 20 x 31 | win | yes |
| simd | write:gsoc-2018.json | 6.16 | 12.67 | 2.049x | [2.043, 2.054] | 1.996..2.069 | [2.045, 2.053] | 64 | 20 x 31 | win | yes |
| simd | write:mesh.json | 2.13 | 1.95 | 0.917x | [0.905, 0.924] | 0.887..0.944 | [0.914, 0.919] | 15 | 20 x 31 | lose | no |
| simd | write:records.json | 3.75 | 2.91 | 0.775x | [0.774, 0.776] | 0.771..0.780 | [0.775, 0.776] | 105 | 20 x 31 | lose | no |
| simd | write:strings_escape_heavy.json | 0.36 | 0.53 | 1.467x | [1.464, 1.470] | 1.454..1.478 | [1.465, 1.468] | 37 | 20 x 31 | win | yes |
| simd | write:tiny_objects.json | 2.36 | 2.62 | 1.116x | [1.112, 1.122] | 1.106..1.141 | [1.113, 1.120] | 76 | 20 x 31 | win | yes |
| simd | write:twitter.json | 8.66 | 11.07 | 1.269x | [1.266, 1.272] | 1.258..1.277 | [1.268, 1.270] | 60 | 20 x 31 | win | yes |
| simd | write:update-center.json | 6.60 | 9.06 | 1.364x | [1.359, 1.370] | 1.347..1.387 | [1.362, 1.366] | 66 | 20 x 31 | win | yes |

Geometric mean of ratios, scalar (supplementary only): 0.758x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.148x over 21 workloads
