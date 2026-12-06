| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI | IQR | Outliers | Pairs | Verdict |
| --- | --- | ---: | ---: | ---: | --- | --- | ---: | ---: | --- |
| scalar | parse:canada.json | 2.23 | 1.20 | 0.538x | [0.537, 0.539] | [0.535, 0.540] | 5 | 93 | lose |
| scalar | parse:citm_catalog.json | 5.49 | 2.12 | 0.385x | [0.384, 0.386] | [0.382, 0.388] | 5 | 93 | lose |
| scalar | parse:github_events.json | 5.30 | 2.21 | 0.418x | [0.418, 0.419] | [0.416, 0.420] | 3 | 93 | lose |
| scalar | parse:gsoc-2018.json | 5.34 | 2.41 | 0.452x | [0.449, 0.454] | [0.446, 0.457] | 0 | 93 | lose |
| scalar | parse:mesh.json | 1.87 | 1.11 | 0.593x | [0.587, 0.600] | [0.578, 0.607] | 2 | 93 | lose |
| scalar | parse:records.json | 2.87 | 1.37 | 0.477x | [0.476, 0.479] | [0.474, 0.483] | 5 | 93 | lose |
| scalar | parse:strings_escape_heavy.json | 0.31 | 0.59 | 1.910x | [1.897, 1.917] | [1.879, 1.926] | 5 | 93 | win |
| scalar | parse:tiny_objects.json | 2.36 | 1.14 | 0.483x | [0.482, 0.485] | [0.480, 0.488] | 13 | 93 | lose |
| scalar | parse:twitter.json | 5.17 | 1.90 | 0.367x | [0.366, 0.368] | [0.365, 0.370] | 4 | 93 | lose |
| scalar | parse:update-center.json | 4.40 | 2.09 | 0.475x | [0.473, 0.477] | [0.470, 0.479] | 9 | 93 | lose |
| scalar | serde:user_records_10MB | 2.50 | 1.38 | 0.550x | [0.546, 0.561] | [0.538, 0.594] | 21 | 93 | lose |
| scalar | write:canada.json | 1.65 | 1.38 | 0.837x | [0.834, 0.838] | [0.831, 0.843] | 3 | 93 | lose |
| scalar | write:citm_catalog.json | 18.15 | 16.62 | 0.919x | [0.917, 0.920] | [0.911, 0.923] | 14 | 93 | lose |
| scalar | write:github_events.json | 10.21 | 10.19 | 0.997x | [0.995, 1.000] | [0.992, 1.004] | 3 | 93 | lose |
| scalar | write:gsoc-2018.json | 6.89 | 4.24 | 0.617x | [0.615, 0.619] | [0.611, 0.622] | 5 | 93 | lose |
| scalar | write:mesh.json | 2.24 | 1.79 | 0.799x | [0.797, 0.801] | [0.794, 0.803] | 10 | 93 | lose |
| scalar | write:records.json | 4.32 | 3.30 | 0.764x | [0.763, 0.766] | [0.761, 0.769] | 5 | 93 | lose |
| scalar | write:strings_escape_heavy.json | 0.37 | 0.31 | 0.829x | [0.824, 0.833] | [0.812, 0.842] | 0 | 93 | lose |
| scalar | write:tiny_objects.json | 2.90 | 2.61 | 0.897x | [0.893, 0.900] | [0.887, 0.921] | 19 | 93 | lose |
| scalar | write:twitter.json | 9.49 | 10.19 | 1.072x | [1.070, 1.074] | [1.066, 1.077] | 5 | 93 | win |
| scalar | write:update-center.json | 7.49 | 8.42 | 1.123x | [1.120, 1.125] | [1.115, 1.135] | 16 | 93 | win |
| simd | parse:canada.json | 2.23 | 2.24 | 1.005x | [1.004, 1.006] | [1.000, 1.010] | 7 | 93 | win |
| simd | parse:citm_catalog.json | 5.51 | 5.48 | 0.993x | [0.990, 0.995] | [0.987, 0.999] | 9 | 93 | lose |
| simd | parse:github_events.json | 5.24 | 6.15 | 1.174x | [1.169, 1.178] | [1.163, 1.183] | 3 | 93 | win |
| simd | parse:gsoc-2018.json | 5.31 | 7.59 | 1.444x | [1.426, 1.449] | [1.410, 1.466] | 13 | 93 | win |
| simd | parse:mesh.json | 1.87 | 1.91 | 1.020x | [1.009, 1.030] | [0.993, 1.039] | 0 | 93 | win |
| simd | parse:records.json | 2.83 | 2.20 | 0.777x | [0.774, 0.781] | [0.769, 0.790] | 3 | 93 | lose |
| simd | parse:strings_escape_heavy.json | 0.31 | 1.13 | 3.631x | [3.617, 3.654] | [3.601, 3.676] | 9 | 93 | win |
| simd | parse:tiny_objects.json | 2.25 | 1.67 | 0.748x | [0.743, 0.750] | [0.737, 0.754] | 14 | 93 | lose |
| simd | parse:twitter.json | 5.15 | 5.22 | 1.013x | [1.010, 1.015] | [1.003, 1.020] | 3 | 93 | win |
| simd | parse:update-center.json | 4.34 | 4.82 | 1.108x | [1.103, 1.116] | [1.095, 1.124] | 9 | 93 | win |
| simd | serde:user_records_10MB | 2.49 | 2.23 | 0.900x | [0.887, 0.909] | [0.878, 0.941] | 11 | 93 | lose |
| simd | write:canada.json | 1.65 | 1.56 | 0.949x | [0.947, 0.951] | [0.945, 0.954] | 4 | 93 | lose |
| simd | write:citm_catalog.json | 17.53 | 16.23 | 0.922x | [0.921, 0.923] | [0.919, 0.928] | 22 | 93 | lose |
| simd | write:github_events.json | 10.13 | 12.17 | 1.202x | [1.198, 1.205] | [1.194, 1.213] | 6 | 93 | win |
| simd | write:gsoc-2018.json | 6.88 | 14.16 | 2.060x | [2.049, 2.066] | [2.028, 2.079] | 9 | 93 | win |
| simd | write:mesh.json | 2.24 | 2.02 | 0.906x | [0.903, 0.908] | [0.899, 0.911] | 6 | 93 | lose |
| simd | write:records.json | 4.33 | 3.35 | 0.772x | [0.771, 0.774] | [0.768, 0.777] | 8 | 93 | lose |
| simd | write:strings_escape_heavy.json | 0.37 | 0.26 | 0.715x | [0.710, 0.718] | [0.705, 0.724] | 4 | 93 | lose |
| simd | write:tiny_objects.json | 2.86 | 2.64 | 0.900x | [0.895, 0.907] | [0.890, 0.918] | 15 | 93 | lose |
| simd | write:twitter.json | 9.35 | 11.66 | 1.248x | [1.245, 1.250] | [1.241, 1.253] | 5 | 93 | win |
| simd | write:update-center.json | 7.44 | 10.25 | 1.379x | [1.373, 1.386] | [1.367, 1.389] | 7 | 93 | win |

Geometric mean of ratios, scalar (supplementary only): 0.674x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.091x over 21 workloads
