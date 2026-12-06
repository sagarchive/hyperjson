| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI | IQR | Outliers | Pairs | Verdict |
| --- | --- | ---: | ---: | ---: | --- | --- | ---: | ---: | --- |
| scalar | parse:canada.json | 2.24 | 0.86 | 0.383x | [0.382, 0.384] | [0.381, 0.385] | 4 | 93 | lose |
| scalar | parse:citm_catalog.json | 5.54 | 1.02 | 0.185x | [0.184, 0.185] | [0.184, 0.186] | 4 | 93 | lose |
| scalar | parse:github_events.json | 5.23 | 1.02 | 0.196x | [0.195, 0.196] | [0.195, 0.197] | 4 | 93 | lose |
| scalar | parse:gsoc-2018.json | 5.34 | 1.08 | 0.203x | [0.203, 0.204] | [0.201, 0.205] | 6 | 93 | lose |
| scalar | parse:mesh.json | 1.95 | 0.80 | 0.413x | [0.411, 0.414] | [0.410, 0.415] | 7 | 93 | lose |
| scalar | parse:records.json | 2.92 | 0.87 | 0.296x | [0.295, 0.298] | [0.293, 0.300] | 7 | 93 | lose |
| scalar | parse:strings_escape_heavy.json | 0.31 | 0.46 | 1.486x | [1.483, 1.489] | [1.476, 1.498] | 4 | 93 | win |
| scalar | parse:tiny_objects.json | 2.43 | 0.76 | 0.314x | [0.312, 0.315] | [0.310, 0.317] | 2 | 93 | lose |
| scalar | parse:twitter.json | 5.11 | 0.97 | 0.191x | [0.190, 0.192] | [0.190, 0.193] | 1 | 93 | lose |
| scalar | parse:update-center.json | 4.36 | 1.07 | 0.246x | [0.246, 0.248] | [0.244, 0.249] | 6 | 93 | lose |
| scalar | serde:user_records_10MB | 2.43 | 0.84 | 0.345x | [0.341, 0.350] | [0.336, 0.355] | 7 | 93 | lose |
| scalar | write:canada.json | 1.65 | 1.37 | 0.834x | [0.832, 0.836] | [0.828, 0.839] | 5 | 93 | lose |
| scalar | write:citm_catalog.json | 18.24 | 16.79 | 0.920x | [0.919, 0.922] | [0.916, 0.925] | 4 | 93 | lose |
| scalar | write:github_events.json | 10.18 | 10.17 | 1.000x | [0.997, 1.002] | [0.994, 1.008] | 5 | 93 | indistinguishable |
| scalar | write:gsoc-2018.json | 6.88 | 4.33 | 0.631x | [0.629, 0.633] | [0.625, 0.636] | 10 | 93 | lose |
| scalar | write:mesh.json | 2.20 | 1.78 | 0.810x | [0.809, 0.811] | [0.806, 0.815] | 7 | 93 | lose |
| scalar | write:records.json | 4.34 | 3.31 | 0.762x | [0.761, 0.764] | [0.759, 0.767] | 3 | 93 | lose |
| scalar | write:strings_escape_heavy.json | 0.37 | 0.30 | 0.828x | [0.825, 0.833] | [0.821, 0.843] | 3 | 93 | lose |
| scalar | write:tiny_objects.json | 2.89 | 2.73 | 0.950x | [0.945, 0.954] | [0.938, 0.967] | 12 | 93 | lose |
| scalar | write:twitter.json | 9.40 | 10.17 | 1.081x | [1.078, 1.083] | [1.074, 1.088] | 7 | 93 | win |
| scalar | write:update-center.json | 7.45 | 8.47 | 1.137x | [1.134, 1.143] | [1.130, 1.151] | 13 | 93 | win |
| simd | parse:canada.json | 2.23 | 2.25 | 1.005x | [1.003, 1.008] | [0.999, 1.010] | 2 | 93 | win |
| simd | parse:citm_catalog.json | 5.53 | 5.48 | 0.992x | [0.989, 0.995] | [0.986, 0.999] | 5 | 93 | lose |
| simd | parse:github_events.json | 5.25 | 6.13 | 1.170x | [1.167, 1.173] | [1.162, 1.179] | 2 | 93 | win |
| simd | parse:gsoc-2018.json | 5.33 | 7.68 | 1.444x | [1.434, 1.453] | [1.408, 1.473] | 7 | 93 | win |
| simd | parse:mesh.json | 1.94 | 1.91 | 0.988x | [0.984, 0.992] | [0.977, 1.007] | 8 | 93 | lose |
| simd | parse:records.json | 2.83 | 2.21 | 0.779x | [0.777, 0.781] | [0.772, 0.786] | 11 | 93 | lose |
| simd | parse:strings_escape_heavy.json | 0.31 | 1.14 | 3.656x | [3.635, 3.669] | [3.604, 3.696] | 2 | 93 | win |
| simd | parse:tiny_objects.json | 2.41 | 1.79 | 0.744x | [0.742, 0.747] | [0.738, 0.751] | 6 | 93 | lose |
| simd | parse:twitter.json | 5.16 | 5.26 | 1.016x | [1.011, 1.018] | [1.005, 1.022] | 7 | 93 | win |
| simd | parse:update-center.json | 4.34 | 4.78 | 1.103x | [1.095, 1.107] | [1.084, 1.117] | 7 | 93 | win |
| simd | serde:user_records_10MB | 2.47 | 2.21 | 0.898x | [0.880, 0.909] | [0.862, 0.952] | 9 | 93 | lose |
| simd | write:canada.json | 1.65 | 1.57 | 0.950x | [0.948, 0.952] | [0.944, 0.956] | 9 | 93 | lose |
| simd | write:citm_catalog.json | 18.26 | 16.78 | 0.919x | [0.917, 0.920] | [0.914, 0.923] | 3 | 93 | lose |
| simd | write:github_events.json | 10.15 | 12.19 | 1.203x | [1.197, 1.204] | [1.187, 1.211] | 7 | 93 | win |
| simd | write:gsoc-2018.json | 6.89 | 14.16 | 2.046x | [2.031, 2.062] | [2.014, 2.092] | 7 | 93 | win |
| simd | write:mesh.json | 2.24 | 2.03 | 0.908x | [0.905, 0.909] | [0.900, 0.914] | 4 | 93 | lose |
| simd | write:records.json | 4.33 | 3.35 | 0.774x | [0.772, 0.775] | [0.769, 0.776] | 6 | 93 | lose |
| simd | write:strings_escape_heavy.json | 0.37 | 0.26 | 0.711x | [0.708, 0.715] | [0.701, 0.721] | 3 | 93 | lose |
| simd | write:tiny_objects.json | 3.04 | 2.72 | 0.895x | [0.891, 0.901] | [0.885, 0.913] | 11 | 93 | lose |
| simd | write:twitter.json | 9.30 | 11.64 | 1.252x | [1.248, 1.255] | [1.243, 1.262] | 5 | 93 | win |
| simd | write:update-center.json | 7.44 | 10.26 | 1.380x | [1.375, 1.386] | [1.362, 1.397] | 11 | 93 | win |

Geometric mean of ratios, scalar (supplementary only): 0.511x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.088x over 21 workloads
