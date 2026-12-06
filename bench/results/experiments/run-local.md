| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI | IQR | Outliers | Pairs | Verdict |
| --- | --- | ---: | ---: | ---: | --- | --- | ---: | ---: | --- |
| scalar | parse:canada.json | 2.26 | 0.87 | 0.385x | [0.384, 0.385] | [0.383, 0.386] | 14 | 93 | lose |
| scalar | parse:citm_catalog.json | 5.55 | 1.02 | 0.184x | [0.184, 0.184] | [0.183, 0.185] | 20 | 93 | lose |
| scalar | parse:github_events.json | 5.15 | 1.01 | 0.196x | [0.195, 0.197] | [0.194, 0.199] | 26 | 93 | lose |
| scalar | parse:gsoc-2018.json | 5.34 | 1.06 | 0.199x | [0.199, 0.201] | [0.198, 0.202] | 10 | 93 | lose |
| scalar | parse:mesh.json | 1.96 | 0.81 | 0.410x | [0.409, 0.411] | [0.405, 0.413] | 8 | 93 | lose |
| scalar | parse:records.json | 2.94 | 0.85 | 0.291x | [0.288, 0.292] | [0.280, 0.294] | 19 | 93 | lose |
| scalar | parse:strings_escape_heavy.json | 0.31 | 0.46 | 1.468x | [1.466, 1.472] | [1.459, 1.477] | 8 | 93 | win |
| scalar | parse:tiny_objects.json | 2.37 | 0.79 | 0.327x | [0.326, 0.331] | [0.324, 0.334] | 13 | 93 | lose |
| scalar | parse:twitter.json | 5.19 | 0.96 | 0.184x | [0.183, 0.185] | [0.182, 0.186] | 16 | 93 | lose |
| scalar | parse:update-center.json | 4.38 | 1.06 | 0.240x | [0.238, 0.242] | [0.237, 0.245] | 16 | 93 | lose |
| scalar | serde:user_records_10MB | 2.45 | 0.84 | 0.339x | [0.337, 0.342] | [0.333, 0.358] | 10 | 93 | lose |
| scalar | write:canada.json | 1.65 | 1.38 | 0.837x | [0.835, 0.840] | [0.832, 0.843] | 4 | 93 | lose |
| scalar | write:citm_catalog.json | 17.09 | 16.21 | 0.931x | [0.928, 0.936] | [0.922, 0.948] | 18 | 93 | lose |
| scalar | write:github_events.json | 10.10 | 10.12 | 0.998x | [0.986, 1.008] | [0.981, 1.017] | 6 | 93 | indistinguishable |
| scalar | write:gsoc-2018.json | 6.82 | 4.20 | 0.617x | [0.615, 0.620] | [0.609, 0.626] | 16 | 93 | lose |
| scalar | write:mesh.json | 2.20 | 1.80 | 0.820x | [0.817, 0.822] | [0.814, 0.829] | 12 | 93 | lose |
| scalar | write:records.json | 4.31 | 3.31 | 0.768x | [0.767, 0.770] | [0.765, 0.773] | 19 | 93 | lose |
| scalar | write:strings_escape_heavy.json | 0.37 | 0.31 | 0.838x | [0.830, 0.847] | [0.813, 0.857] | 5 | 93 | lose |
| scalar | write:tiny_objects.json | 2.79 | 2.64 | 0.936x | [0.932, 0.942] | [0.918, 0.963] | 16 | 93 | lose |
| scalar | write:twitter.json | 9.50 | 10.11 | 1.064x | [1.060, 1.069] | [1.052, 1.078] | 8 | 93 | win |
| scalar | write:update-center.json | 7.48 | 8.49 | 1.129x | [1.125, 1.132] | [1.118, 1.142] | 21 | 93 | win |
| simd | parse:canada.json | 2.25 | 2.38 | 1.060x | [1.059, 1.063] | [1.057, 1.067] | 17 | 93 | win |
| simd | parse:citm_catalog.json | 5.53 | 5.52 | 0.993x | [0.990, 0.996] | [0.987, 1.002] | 14 | 93 | lose |
| simd | parse:github_events.json | 5.25 | 5.97 | 1.137x | [1.133, 1.143] | [1.127, 1.152] | 12 | 93 | win |
| simd | parse:gsoc-2018.json | 5.36 | 7.20 | 1.349x | [1.340, 1.355] | [1.323, 1.373] | 8 | 93 | win |
| simd | parse:mesh.json | 1.95 | 1.95 | 0.995x | [0.990, 1.000] | [0.987, 1.005] | 4 | 93 | lose |
| simd | parse:records.json | 2.89 | 2.21 | 0.764x | [0.756, 0.768] | [0.747, 0.774] | 5 | 93 | lose |
| simd | parse:strings_escape_heavy.json | 0.31 | 1.12 | 3.606x | [3.595, 3.615] | [3.571, 3.637] | 6 | 93 | win |
| simd | parse:tiny_objects.json | 2.28 | 1.74 | 0.769x | [0.765, 0.772] | [0.757, 0.780] | 17 | 93 | lose |
| simd | parse:twitter.json | 5.23 | 5.03 | 0.963x | [0.961, 0.967] | [0.956, 0.974] | 19 | 93 | lose |
| simd | parse:update-center.json | 4.39 | 4.42 | 1.000x | [0.997, 1.006] | [0.991, 1.016] | 15 | 93 | indistinguishable |
| simd | serde:user_records_10MB | 2.48 | 2.21 | 0.889x | [0.882, 0.905] | [0.866, 0.933] | 13 | 93 | lose |
| simd | write:canada.json | 1.66 | 1.56 | 0.943x | [0.941, 0.945] | [0.938, 0.950] | 13 | 93 | lose |
| simd | write:citm_catalog.json | 17.69 | 16.23 | 0.922x | [0.921, 0.924] | [0.918, 0.929] | 14 | 93 | lose |
| simd | write:github_events.json | 10.05 | 12.12 | 1.199x | [1.192, 1.206] | [1.178, 1.218] | 15 | 93 | win |
| simd | write:gsoc-2018.json | 6.92 | 14.09 | 2.043x | [2.028, 2.064] | [1.984, 2.076] | 9 | 93 | win |
| simd | write:mesh.json | 2.21 | 2.02 | 0.917x | [0.914, 0.921] | [0.909, 0.929] | 17 | 93 | lose |
| simd | write:records.json | 4.29 | 3.36 | 0.782x | [0.780, 0.784] | [0.778, 0.794] | 24 | 93 | lose |
| simd | write:strings_escape_heavy.json | 0.37 | 0.26 | 0.715x | [0.711, 0.719] | [0.699, 0.725] | 5 | 93 | lose |
| simd | write:tiny_objects.json | 2.74 | 2.70 | 0.957x | [0.947, 0.979] | [0.934, 1.010] | 4 | 93 | lose |
| simd | write:twitter.json | 9.38 | 11.64 | 1.235x | [1.233, 1.239] | [1.224, 1.249] | 15 | 93 | win |
| simd | write:update-center.json | 7.41 | 10.18 | 1.368x | [1.362, 1.377] | [1.347, 1.386] | 20 | 93 | win |

Geometric mean of ratios, scalar (supplementary only): 0.508x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.081x over 21 workloads
