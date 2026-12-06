| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |
| layout-pad0-a | parse:canada.json | 2.23 | 2.24 | 1.007x | [1.002, 1.013] | 1.001..1.014 | [1.004, 1.009] | 24 | 5 x 31 | win | no |
| layout-pad0-a | parse:citm_catalog.json | 5.48 | 5.46 | 0.996x | [0.992, 1.000] | 0.990..1.000 | [0.994, 0.998] | 27 | 5 x 31 | lose | no |
| layout-pad0-a | parse:github_events.json | 5.30 | 6.14 | 1.160x | [1.155, 1.164] | 1.152..1.165 | [1.158, 1.162] | 19 | 5 x 31 | win | yes |
| layout-pad0-a | parse:gsoc-2018.json | 5.38 | 7.72 | 1.442x | [1.428, 1.454] | 1.425..1.458 | [1.433, 1.450] | 17 | 5 x 31 | win | yes |
| layout-pad0-a | parse:mesh.json | 1.83 | 1.91 | 1.034x | [0.993, 1.045] | 0.989..1.048 | [1.027, 1.038] | 9 | 5 x 31 | indistinguishable | no |
| layout-pad0-a | parse:records.json | 2.87 | 2.21 | 0.758x | [0.735, 0.776] | 0.732..0.779 | [0.750, 0.765] | 7 | 5 x 31 | lose | no |
| layout-pad0-a | parse:strings_escape_heavy.json | 0.31 | 1.11 | 3.573x | [3.558, 3.597] | 3.553..3.595 | [3.563, 3.586] | 24 | 5 x 31 | win | yes |
| layout-pad0-a | parse:tiny_objects.json | 2.21 | 1.67 | 0.753x | [0.737, 0.760] | 0.734..0.760 | [0.748, 0.757] | 18 | 5 x 31 | lose | no |
| layout-pad0-a | parse:twitter.json | 5.25 | 5.23 | 0.999x | [0.993, 1.004] | 0.995..1.006 | [0.997, 1.002] | 15 | 5 x 31 | indistinguishable | no |
| layout-pad0-a | parse:update-center.json | 4.34 | 4.72 | 1.094x | [1.081, 1.102] | 1.069..1.104 | [1.087, 1.099] | 16 | 5 x 31 | win | yes |
| layout-pad0-a | serde:user_records_10MB | 2.45 | 2.24 | 0.907x | [0.898, 0.920] | 0.897..0.919 | [0.902, 0.917] | 26 | 5 x 31 | lose | no |
| layout-pad0-a | write:canada.json | 1.64 | 1.57 | 0.956x | [0.951, 0.960] | 0.951..0.962 | [0.954, 0.957] | 10 | 5 x 31 | lose | no |
| layout-pad0-a | write:citm_catalog.json | 16.99 | 15.77 | 0.928x | [0.925, 0.932] | 0.924..0.933 | [0.927, 0.930] | 32 | 5 x 31 | lose | no |
| layout-pad0-a | write:github_events.json | 10.19 | 12.29 | 1.207x | [1.202, 1.212] | 1.200..1.212 | [1.204, 1.210] | 10 | 5 x 31 | win | yes |
| layout-pad0-a | write:gsoc-2018.json | 6.94 | 14.25 | 2.051x | [2.039, 2.064] | 2.038..2.072 | [2.046, 2.059] | 14 | 5 x 31 | win | yes |
| layout-pad0-a | write:mesh.json | 2.21 | 2.02 | 0.923x | [0.915, 0.931] | 0.913..0.938 | [0.920, 0.926] | 4 | 5 x 31 | lose | no |
| layout-pad0-a | write:records.json | 4.27 | 3.34 | 0.775x | [0.770, 0.785] | 0.768..0.787 | [0.773, 0.779] | 19 | 5 x 31 | lose | no |
| layout-pad0-a | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.450x | [1.445, 1.458] | 1.435..1.459 | [1.448, 1.456] | 21 | 5 x 31 | win | yes |
| layout-pad0-a | write:tiny_objects.json | 2.71 | 2.56 | 0.947x | [0.943, 0.956] | 0.940..0.959 | [0.944, 0.951] | 37 | 5 x 31 | lose | no |
| layout-pad0-a | write:twitter.json | 9.57 | 11.72 | 1.226x | [1.222, 1.231] | 1.220..1.231 | [1.223, 1.229] | 6 | 5 x 31 | win | yes |
| layout-pad0-a | write:update-center.json | 7.38 | 10.24 | 1.386x | [1.380, 1.391] | 1.380..1.391 | [1.381, 1.391] | 19 | 5 x 31 | win | yes |
| layout-pad0-b | parse:canada.json | 2.21 | 2.22 | 1.003x | [1.000, 1.005] | 0.999..1.005 | [1.002, 1.004] | 26 | 5 x 31 | win | no |
| layout-pad0-b | parse:citm_catalog.json | 5.45 | 5.38 | 0.996x | [0.987, 0.998] | 0.982..0.998 | [0.993, 0.997] | 27 | 5 x 31 | lose | no |
| layout-pad0-b | parse:github_events.json | 5.27 | 6.09 | 1.154x | [1.151, 1.157] | 1.148..1.158 | [1.151, 1.157] | 28 | 5 x 31 | win | yes |
| layout-pad0-b | parse:gsoc-2018.json | 5.38 | 7.72 | 1.435x | [1.425, 1.443] | 1.414..1.446 | [1.428, 1.442] | 21 | 5 x 31 | win | yes |
| layout-pad0-b | parse:mesh.json | 1.91 | 1.93 | 0.994x | [0.977, 1.033] | 0.974..1.044 | [0.984, 1.008] | 8 | 5 x 31 | indistinguishable | no |
| layout-pad0-b | parse:records.json | 2.85 | 2.17 | 0.753x | [0.746, 0.766] | 0.746..0.771 | [0.750, 0.758] | 12 | 5 x 31 | lose | no |
| layout-pad0-b | parse:strings_escape_heavy.json | 0.31 | 1.09 | 3.490x | [3.478, 3.519] | 3.475..3.528 | [3.481, 3.497] | 25 | 5 x 31 | win | yes |
| layout-pad0-b | parse:tiny_objects.json | 2.25 | 1.67 | 0.741x | [0.733, 0.758] | 0.733..0.770 | [0.737, 0.743] | 30 | 5 x 31 | lose | no |
| layout-pad0-b | parse:twitter.json | 5.15 | 5.17 | 1.006x | [0.998, 1.018] | 0.995..1.021 | [1.003, 1.009] | 13 | 5 x 31 | indistinguishable | no |
| layout-pad0-b | parse:update-center.json | 4.35 | 4.75 | 1.092x | [1.076, 1.102] | 1.071..1.104 | [1.089, 1.100] | 25 | 5 x 31 | win | yes |
| layout-pad0-b | serde:user_records_10MB | 2.52 | 2.21 | 0.860x | [0.852, 0.875] | 0.849..0.878 | [0.855, 0.871] | 17 | 5 x 31 | lose | no |
| layout-pad0-b | write:canada.json | 1.65 | 1.57 | 0.948x | [0.946, 0.953] | 0.945..0.956 | [0.947, 0.950] | 12 | 5 x 31 | lose | no |
| layout-pad0-b | write:citm_catalog.json | 17.03 | 15.80 | 0.929x | [0.926, 0.934] | 0.926..0.934 | [0.926, 0.931] | 34 | 5 x 31 | lose | no |
| layout-pad0-b | write:github_events.json | 10.27 | 12.21 | 1.190x | [1.181, 1.196] | 1.174..1.197 | [1.187, 1.194] | 11 | 5 x 31 | win | yes |
| layout-pad0-b | write:gsoc-2018.json | 6.95 | 14.06 | 2.025x | [2.012, 2.029] | 2.012..2.029 | [2.014, 2.029] | 22 | 5 x 31 | win | yes |
| layout-pad0-b | write:mesh.json | 2.25 | 2.03 | 0.903x | [0.901, 0.906] | 0.901..0.912 | [0.902, 0.905] | 19 | 5 x 31 | lose | no |
| layout-pad0-b | write:records.json | 4.25 | 3.34 | 0.778x | [0.776, 0.780] | 0.776..0.780 | [0.777, 0.780] | 37 | 5 x 31 | lose | no |
| layout-pad0-b | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.464x | [1.456, 1.472] | 1.456..1.474 | [1.460, 1.470] | 26 | 5 x 31 | win | yes |
| layout-pad0-b | write:tiny_objects.json | 2.85 | 2.56 | 0.899x | [0.891, 0.923] | 0.892..0.939 | [0.893, 0.911] | 26 | 5 x 31 | lose | no |
| layout-pad0-b | write:twitter.json | 9.26 | 11.64 | 1.261x | [1.250, 1.271] | 1.244..1.283 | [1.258, 1.265] | 19 | 5 x 31 | win | yes |
| layout-pad0-b | write:update-center.json | 7.45 | 10.24 | 1.368x | [1.344, 1.381] | 1.339..1.385 | [1.363, 1.373] | 20 | 5 x 31 | win | yes |
| layout-pad16-a | parse:canada.json | 2.21 | 2.23 | 1.010x | [1.006, 1.014] | 1.005..1.014 | [1.009, 1.012] | 29 | 5 x 31 | win | no |
| layout-pad16-a | parse:citm_catalog.json | 5.49 | 5.42 | 0.992x | [0.987, 0.998] | 0.986..0.999 | [0.989, 0.995] | 20 | 5 x 31 | lose | no |
| layout-pad16-a | parse:github_events.json | 5.26 | 6.10 | 1.162x | [1.155, 1.166] | 1.153..1.169 | [1.158, 1.164] | 16 | 5 x 31 | win | yes |
| layout-pad16-a | parse:gsoc-2018.json | 5.35 | 7.59 | 1.418x | [1.408, 1.429] | 1.408..1.432 | [1.412, 1.428] | 12 | 5 x 31 | win | yes |
| layout-pad16-a | parse:mesh.json | 1.92 | 1.92 | 0.988x | [0.971, 1.005] | 0.969..1.005 | [0.980, 0.995] | 11 | 5 x 31 | indistinguishable | no |
| layout-pad16-a | parse:records.json | 2.85 | 2.18 | 0.759x | [0.749, 0.763] | 0.747..0.770 | [0.755, 0.761] | 11 | 5 x 31 | lose | no |
| layout-pad16-a | parse:strings_escape_heavy.json | 0.31 | 1.09 | 3.478x | [3.470, 3.491] | 3.467..3.495 | [3.473, 3.487] | 7 | 5 x 31 | win | yes |
| layout-pad16-a | parse:tiny_objects.json | 2.24 | 1.66 | 0.742x | [0.737, 0.746] | 0.735..0.745 | [0.740, 0.744] | 35 | 5 x 31 | lose | no |
| layout-pad16-a | parse:twitter.json | 5.17 | 5.20 | 1.013x | [1.003, 1.021] | 1.000..1.023 | [1.008, 1.015] | 6 | 5 x 31 | win | no |
| layout-pad16-a | parse:update-center.json | 4.30 | 4.70 | 1.093x | [1.081, 1.100] | 1.076..1.100 | [1.088, 1.097] | 35 | 5 x 31 | win | yes |
| layout-pad16-a | serde:user_records_10MB | 2.46 | 2.20 | 0.882x | [0.873, 0.894] | 0.872..0.894 | [0.876, 0.890] | 24 | 5 x 31 | lose | no |
| layout-pad16-a | write:canada.json | 1.65 | 1.57 | 0.948x | [0.946, 0.950] | 0.945..0.951 | [0.947, 0.949] | 21 | 5 x 31 | lose | no |
| layout-pad16-a | write:citm_catalog.json | 16.99 | 15.63 | 0.919x | [0.917, 0.922] | 0.917..0.923 | [0.918, 0.921] | 41 | 5 x 31 | lose | no |
| layout-pad16-a | write:github_events.json | 10.15 | 12.25 | 1.206x | [1.194, 1.218] | 1.186..1.224 | [1.202, 1.210] | 7 | 5 x 31 | win | yes |
| layout-pad16-a | write:gsoc-2018.json | 6.93 | 13.97 | 2.008x | [1.998, 2.018] | 1.995..2.017 | [2.001, 2.017] | 22 | 5 x 31 | win | yes |
| layout-pad16-a | write:mesh.json | 2.27 | 2.02 | 0.889x | [0.884, 0.898] | 0.884..0.902 | [0.886, 0.890] | 6 | 5 x 31 | lose | no |
| layout-pad16-a | write:records.json | 4.29 | 3.35 | 0.777x | [0.776, 0.779] | 0.776..0.779 | [0.777, 0.779] | 36 | 5 x 31 | lose | no |
| layout-pad16-a | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.454x | [1.443, 1.461] | 1.435..1.461 | [1.450, 1.457] | 24 | 5 x 31 | win | yes |
| layout-pad16-a | write:tiny_objects.json | 2.84 | 2.56 | 0.905x | [0.897, 0.926] | 0.895..0.930 | [0.899, 0.914] | 26 | 5 x 31 | lose | no |
| layout-pad16-a | write:twitter.json | 9.18 | 11.69 | 1.272x | [1.269, 1.275] | 1.266..1.276 | [1.270, 1.274] | 19 | 5 x 31 | win | yes |
| layout-pad16-a | write:update-center.json | 7.50 | 10.28 | 1.371x | [1.359, 1.377] | 1.353..1.378 | [1.367, 1.373] | 18 | 5 x 31 | win | yes |
| layout-pad16-b | parse:canada.json | 2.24 | 2.24 | 1.004x | [1.001, 1.007] | 1.001..1.007 | [1.003, 1.006] | 20 | 5 x 31 | win | no |
| layout-pad16-b | parse:citm_catalog.json | 5.51 | 5.45 | 0.987x | [0.984, 0.989] | 0.984..0.991 | [0.985, 0.989] | 25 | 5 x 31 | lose | no |
| layout-pad16-b | parse:github_events.json | 5.31 | 6.04 | 1.137x | [1.133, 1.141] | 1.130..1.141 | [1.137, 1.140] | 18 | 5 x 31 | win | yes |
| layout-pad16-b | parse:gsoc-2018.json | 5.36 | 7.60 | 1.420x | [1.395, 1.436] | 1.384..1.436 | [1.410, 1.429] | 16 | 5 x 31 | win | yes |
| layout-pad16-b | parse:mesh.json | 1.91 | 1.92 | 0.991x | [0.981, 1.039] | 0.981..1.055 | [0.986, 1.002] | 23 | 5 x 31 | indistinguishable | no |
| layout-pad16-b | parse:records.json | 2.95 | 2.19 | 0.746x | [0.741, 0.751] | 0.733..0.752 | [0.744, 0.749] | 21 | 5 x 31 | lose | no |
| layout-pad16-b | parse:strings_escape_heavy.json | 0.31 | 1.09 | 3.481x | [3.466, 3.501] | 3.461..3.503 | [3.472, 3.494] | 22 | 5 x 31 | win | yes |
| layout-pad16-b | parse:tiny_objects.json | 2.24 | 1.61 | 0.720x | [0.713, 0.724] | 0.713..0.725 | [0.718, 0.722] | 25 | 5 x 31 | lose | no |
| layout-pad16-b | parse:twitter.json | 5.18 | 5.11 | 0.988x | [0.974, 0.996] | 0.969..1.004 | [0.984, 0.990] | 13 | 5 x 31 | lose | no |
| layout-pad16-b | parse:update-center.json | 4.43 | 4.64 | 1.057x | [1.044, 1.071] | 1.042..1.077 | [1.048, 1.062] | 20 | 5 x 31 | win | yes |
| layout-pad16-b | serde:user_records_10MB | 2.45 | 2.22 | 0.905x | [0.897, 0.927] | 0.879..0.934 | [0.898, 0.916] | 16 | 5 x 31 | lose | no |
| layout-pad16-b | write:canada.json | 1.65 | 1.57 | 0.946x | [0.944, 0.951] | 0.942..0.954 | [0.945, 0.948] | 19 | 5 x 31 | lose | no |
| layout-pad16-b | write:citm_catalog.json | 17.01 | 15.74 | 0.926x | [0.920, 0.929] | 0.918..0.933 | [0.922, 0.928] | 26 | 5 x 31 | lose | no |
| layout-pad16-b | write:github_events.json | 10.30 | 12.27 | 1.191x | [1.188, 1.199] | 1.188..1.210 | [1.189, 1.194] | 14 | 5 x 31 | win | yes |
| layout-pad16-b | write:gsoc-2018.json | 6.91 | 14.29 | 2.066x | [2.056, 2.075] | 2.057..2.073 | [2.058, 2.072] | 22 | 5 x 31 | win | yes |
| layout-pad16-b | write:mesh.json | 2.24 | 2.03 | 0.907x | [0.903, 0.913] | 0.902..0.918 | [0.905, 0.909] | 18 | 5 x 31 | lose | no |
| layout-pad16-b | write:records.json | 4.22 | 3.32 | 0.777x | [0.776, 0.780] | 0.776..0.780 | [0.776, 0.778] | 34 | 5 x 31 | lose | no |
| layout-pad16-b | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.443x | [1.436, 1.450] | 1.436..1.455 | [1.440, 1.448] | 16 | 5 x 31 | win | yes |
| layout-pad16-b | write:tiny_objects.json | 2.85 | 2.55 | 0.896x | [0.893, 0.900] | 0.894..0.898 | [0.894, 0.898] | 29 | 5 x 31 | lose | no |
| layout-pad16-b | write:twitter.json | 9.27 | 11.70 | 1.262x | [1.256, 1.266] | 1.255..1.266 | [1.260, 1.264] | 9 | 5 x 31 | win | yes |
| layout-pad16-b | write:update-center.json | 7.47 | 10.23 | 1.364x | [1.352, 1.373] | 1.344..1.380 | [1.358, 1.370] | 21 | 5 x 31 | win | yes |
| layout-pad32-a | parse:canada.json | 2.22 | 2.22 | 1.001x | [0.999, 1.003] | 0.999..1.003 | [1.000, 1.002] | 27 | 5 x 31 | indistinguishable | no |
| layout-pad32-a | parse:citm_catalog.json | 5.44 | 5.38 | 0.993x | [0.988, 0.996] | 0.988..0.997 | [0.990, 0.995] | 27 | 5 x 31 | lose | no |
| layout-pad32-a | parse:github_events.json | 5.24 | 6.08 | 1.161x | [1.155, 1.165] | 1.155..1.173 | [1.157, 1.163] | 20 | 5 x 31 | win | yes |
| layout-pad32-a | parse:gsoc-2018.json | 5.32 | 7.46 | 1.407x | [1.398, 1.419] | 1.398..1.424 | [1.399, 1.419] | 12 | 5 x 31 | win | yes |
| layout-pad32-a | parse:mesh.json | 1.80 | 1.92 | 1.040x | [0.997, 1.070] | 0.991..1.075 | [1.020, 1.050] | 3 | 5 x 31 | indistinguishable | no |
| layout-pad32-a | parse:records.json | 2.81 | 2.18 | 0.771x | [0.752, 0.783] | 0.742..0.786 | [0.767, 0.774] | 10 | 5 x 31 | lose | no |
| layout-pad32-a | parse:strings_escape_heavy.json | 0.31 | 1.09 | 3.501x | [3.485, 3.518] | 3.475..3.518 | [3.497, 3.512] | 8 | 5 x 31 | win | yes |
| layout-pad32-a | parse:tiny_objects.json | 2.23 | 1.66 | 0.737x | [0.721, 0.753] | 0.719..0.760 | [0.732, 0.743] | 18 | 5 x 31 | lose | no |
| layout-pad32-a | parse:twitter.json | 5.11 | 5.17 | 1.013x | [1.007, 1.023] | 1.007..1.022 | [1.009, 1.016] | 22 | 5 x 31 | win | no |
| layout-pad32-a | parse:update-center.json | 4.35 | 4.71 | 1.084x | [1.068, 1.099] | 1.058..1.105 | [1.079, 1.092] | 9 | 5 x 31 | win | yes |
| layout-pad32-a | serde:user_records_10MB | 2.46 | 2.22 | 0.893x | [0.884, 0.903] | 0.888..0.908 | [0.885, 0.900] | 25 | 5 x 31 | lose | no |
| layout-pad32-a | write:canada.json | 1.66 | 1.57 | 0.947x | [0.945, 0.949] | 0.945..0.954 | [0.945, 0.948] | 21 | 5 x 31 | lose | no |
| layout-pad32-a | write:citm_catalog.json | 16.99 | 15.76 | 0.928x | [0.926, 0.930] | 0.925..0.930 | [0.927, 0.929] | 30 | 5 x 31 | lose | no |
| layout-pad32-a | write:github_events.json | 10.24 | 12.29 | 1.201x | [1.190, 1.217] | 1.188..1.222 | [1.196, 1.205] | 6 | 5 x 31 | win | yes |
| layout-pad32-a | write:gsoc-2018.json | 6.92 | 13.65 | 1.978x | [1.949, 1.993] | 1.939..2.005 | [1.965, 1.985] | 13 | 5 x 31 | win | yes |
| layout-pad32-a | write:mesh.json | 2.25 | 2.03 | 0.900x | [0.896, 0.908] | 0.896..0.911 | [0.899, 0.902] | 22 | 5 x 31 | lose | no |
| layout-pad32-a | write:records.json | 4.27 | 3.34 | 0.776x | [0.774, 0.778] | 0.772..0.781 | [0.774, 0.777] | 34 | 5 x 31 | lose | no |
| layout-pad32-a | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.448x | [1.442, 1.451] | 1.441..1.451 | [1.443, 1.451] | 24 | 5 x 31 | win | yes |
| layout-pad32-a | write:tiny_objects.json | 2.86 | 2.55 | 0.899x | [0.893, 0.902] | 0.894..0.902 | [0.895, 0.902] | 24 | 5 x 31 | lose | no |
| layout-pad32-a | write:twitter.json | 9.23 | 11.66 | 1.265x | [1.255, 1.272] | 1.247..1.278 | [1.260, 1.268] | 6 | 5 x 31 | win | yes |
| layout-pad32-a | write:update-center.json | 7.47 | 10.30 | 1.376x | [1.362, 1.385] | 1.351..1.389 | [1.374, 1.382] | 20 | 5 x 31 | win | yes |
| layout-pad32-b | parse:canada.json | 2.23 | 2.23 | 0.996x | [0.994, 0.998] | 0.993..0.998 | [0.995, 0.998] | 26 | 5 x 31 | lose | no |
| layout-pad32-b | parse:citm_catalog.json | 5.49 | 5.44 | 0.991x | [0.984, 0.996] | 0.984..1.004 | [0.987, 0.993] | 17 | 5 x 31 | lose | no |
| layout-pad32-b | parse:github_events.json | 5.29 | 6.06 | 1.144x | [1.137, 1.149] | 1.136..1.149 | [1.140, 1.146] | 18 | 5 x 31 | win | yes |
| layout-pad32-b | parse:gsoc-2018.json | 5.33 | 7.43 | 1.406x | [1.387, 1.415] | 1.369..1.413 | [1.398, 1.414] | 21 | 5 x 31 | win | yes |
| layout-pad32-b | parse:mesh.json | 1.95 | 1.94 | 0.993x | [0.987, 1.024] | 0.987..1.042 | [0.990, 0.997] | 39 | 5 x 31 | indistinguishable | no |
| layout-pad32-b | parse:records.json | 2.90 | 2.18 | 0.748x | [0.743, 0.759] | 0.740..0.760 | [0.745, 0.755] | 18 | 5 x 31 | lose | no |
| layout-pad32-b | parse:strings_escape_heavy.json | 0.31 | 1.09 | 3.490x | [3.479, 3.506] | 3.479..3.518 | [3.481, 3.499] | 5 | 5 x 31 | win | yes |
| layout-pad32-b | parse:tiny_objects.json | 2.25 | 1.63 | 0.721x | [0.720, 0.726] | 0.718..0.728 | [0.720, 0.723] | 31 | 5 x 31 | lose | no |
| layout-pad32-b | parse:twitter.json | 5.18 | 5.12 | 0.988x | [0.980, 0.998] | 0.979..1.000 | [0.985, 0.991] | 11 | 5 x 31 | lose | no |
| layout-pad32-b | parse:update-center.json | 4.36 | 4.63 | 1.068x | [1.053, 1.079] | 1.050..1.080 | [1.062, 1.071] | 24 | 5 x 31 | win | yes |
| layout-pad32-b | serde:user_records_10MB | 2.51 | 2.21 | 0.877x | [0.868, 0.886] | 0.864..0.887 | [0.872, 0.883] | 22 | 5 x 31 | lose | no |
| layout-pad32-b | write:canada.json | 1.67 | 1.57 | 0.943x | [0.941, 0.945] | 0.941..0.946 | [0.942, 0.944] | 18 | 5 x 31 | lose | no |
| layout-pad32-b | write:citm_catalog.json | 17.07 | 15.80 | 0.925x | [0.922, 0.928] | 0.921..0.933 | [0.923, 0.927] | 36 | 5 x 31 | lose | no |
| layout-pad32-b | write:github_events.json | 10.30 | 12.26 | 1.193x | [1.187, 1.199] | 1.184..1.209 | [1.190, 1.196] | 7 | 5 x 31 | win | yes |
| layout-pad32-b | write:gsoc-2018.json | 6.88 | 14.16 | 2.054x | [2.042, 2.065] | 2.045..2.062 | [2.045, 2.062] | 19 | 5 x 31 | win | yes |
| layout-pad32-b | write:mesh.json | 2.24 | 2.02 | 0.906x | [0.902, 0.913] | 0.901..0.918 | [0.904, 0.907] | 28 | 5 x 31 | lose | no |
| layout-pad32-b | write:records.json | 4.26 | 3.35 | 0.780x | [0.778, 0.782] | 0.778..0.783 | [0.778, 0.782] | 30 | 5 x 31 | lose | no |
| layout-pad32-b | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.449x | [1.446, 1.454] | 1.444..1.453 | [1.446, 1.454] | 9 | 5 x 31 | win | yes |
| layout-pad32-b | write:tiny_objects.json | 2.85 | 2.56 | 0.896x | [0.890, 0.908] | 0.883..0.914 | [0.894, 0.900] | 20 | 5 x 31 | lose | no |
| layout-pad32-b | write:twitter.json | 9.23 | 11.72 | 1.266x | [1.261, 1.273] | 1.260..1.280 | [1.263, 1.270] | 11 | 5 x 31 | win | yes |
| layout-pad32-b | write:update-center.json | 7.36 | 10.23 | 1.376x | [1.354, 1.385] | 1.340..1.385 | [1.369, 1.383] | 15 | 5 x 31 | win | yes |
| layout-pad48-a | parse:canada.json | 2.22 | 2.24 | 1.008x | [1.006, 1.010] | 1.007..1.010 | [1.007, 1.009] | 31 | 5 x 31 | win | no |
| layout-pad48-a | parse:citm_catalog.json | 5.45 | 5.36 | 0.989x | [0.982, 0.996] | 0.982..0.997 | [0.986, 0.991] | 13 | 5 x 31 | lose | no |
| layout-pad48-a | parse:github_events.json | 5.27 | 6.04 | 1.145x | [1.141, 1.155] | 1.141..1.156 | [1.143, 1.149] | 22 | 5 x 31 | win | yes |
| layout-pad48-a | parse:gsoc-2018.json | 5.35 | 7.64 | 1.432x | [1.415, 1.438] | 1.406..1.441 | [1.423, 1.437] | 15 | 5 x 31 | win | yes |
| layout-pad48-a | parse:mesh.json | 1.90 | 1.93 | 1.007x | [0.996, 1.014] | 0.992..1.015 | [0.999, 1.012] | 3 | 5 x 31 | indistinguishable | no |
| layout-pad48-a | parse:records.json | 2.90 | 2.17 | 0.746x | [0.738, 0.755] | 0.729..0.757 | [0.742, 0.749] | 15 | 5 x 31 | lose | no |
| layout-pad48-a | parse:strings_escape_heavy.json | 0.31 | 1.10 | 3.515x | [3.493, 3.535] | 3.489..3.541 | [3.503, 3.525] | 4 | 5 x 31 | win | yes |
| layout-pad48-a | parse:tiny_objects.json | 2.22 | 1.66 | 0.744x | [0.733, 0.758] | 0.731..0.761 | [0.740, 0.750] | 15 | 5 x 31 | lose | no |
| layout-pad48-a | parse:twitter.json | 5.19 | 5.14 | 0.991x | [0.986, 1.003] | 0.984..1.007 | [0.989, 0.993] | 18 | 5 x 31 | indistinguishable | no |
| layout-pad48-a | parse:update-center.json | 4.36 | 4.64 | 1.063x | [1.053, 1.086] | 1.052..1.092 | [1.059, 1.071] | 14 | 5 x 31 | win | yes |
| layout-pad48-a | serde:user_records_10MB | 2.46 | 2.22 | 0.904x | [0.884, 0.924] | 0.872..0.989 | [0.897, 0.915] | 17 | 5 x 31 | lose | no |
| layout-pad48-a | write:canada.json | 1.66 | 1.57 | 0.944x | [0.942, 0.949] | 0.940..0.952 | [0.943, 0.946] | 14 | 5 x 31 | lose | no |
| layout-pad48-a | write:citm_catalog.json | 16.98 | 15.71 | 0.925x | [0.923, 0.927] | 0.922..0.927 | [0.924, 0.927] | 36 | 5 x 31 | lose | no |
| layout-pad48-a | write:github_events.json | 10.24 | 12.11 | 1.191x | [1.153, 1.200] | 1.142..1.204 | [1.188, 1.196] | 26 | 5 x 31 | win | yes |
| layout-pad48-a | write:gsoc-2018.json | 6.91 | 14.04 | 2.044x | [2.010, 2.060] | 1.990..2.059 | [2.030, 2.055] | 19 | 5 x 31 | win | yes |
| layout-pad48-a | write:mesh.json | 2.24 | 1.98 | 0.882x | [0.881, 0.886] | 0.881..0.887 | [0.881, 0.884] | 23 | 5 x 31 | lose | no |
| layout-pad48-a | write:records.json | 4.29 | 3.35 | 0.777x | [0.774, 0.780] | 0.774..0.782 | [0.775, 0.778] | 26 | 5 x 31 | lose | no |
| layout-pad48-a | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.453x | [1.428, 1.469] | 1.373..1.471 | [1.445, 1.459] | 27 | 5 x 31 | win | yes |
| layout-pad48-a | write:tiny_objects.json | 2.86 | 2.56 | 0.899x | [0.892, 0.903] | 0.891..0.903 | [0.895, 0.902] | 30 | 5 x 31 | lose | no |
| layout-pad48-a | write:twitter.json | 9.27 | 11.66 | 1.258x | [1.251, 1.268] | 1.239..1.270 | [1.256, 1.262] | 13 | 5 x 31 | win | yes |
| layout-pad48-a | write:update-center.json | 7.54 | 10.22 | 1.355x | [1.339, 1.369] | 1.334..1.375 | [1.351, 1.359] | 20 | 5 x 31 | win | yes |
| layout-pad48-b | parse:canada.json | 2.22 | 2.22 | 1.001x | [0.999, 1.004] | 0.999..1.004 | [1.000, 1.003] | 28 | 5 x 31 | indistinguishable | no |
| layout-pad48-b | parse:citm_catalog.json | 5.40 | 5.32 | 0.997x | [0.991, 1.001] | 0.988..1.002 | [0.995, 0.999] | 22 | 5 x 31 | indistinguishable | no |
| layout-pad48-b | parse:github_events.json | 5.27 | 6.07 | 1.152x | [1.145, 1.157] | 1.140..1.160 | [1.150, 1.155] | 18 | 5 x 31 | win | yes |
| layout-pad48-b | parse:gsoc-2018.json | 5.35 | 7.73 | 1.452x | [1.437, 1.463] | 1.433..1.464 | [1.443, 1.458] | 15 | 5 x 31 | win | yes |
| layout-pad48-b | parse:mesh.json | 1.95 | 1.93 | 0.987x | [0.985, 0.993] | 0.985..0.995 | [0.986, 0.989] | 27 | 5 x 31 | lose | no |
| layout-pad48-b | parse:records.json | 2.85 | 2.19 | 0.765x | [0.746, 0.773] | 0.735..0.775 | [0.759, 0.769] | 17 | 5 x 31 | lose | no |
| layout-pad48-b | parse:strings_escape_heavy.json | 0.31 | 1.10 | 3.510x | [3.497, 3.530] | 3.495..3.559 | [3.502, 3.520] | 9 | 5 x 31 | win | yes |
| layout-pad48-b | parse:tiny_objects.json | 2.23 | 1.66 | 0.744x | [0.739, 0.750] | 0.736..0.751 | [0.742, 0.746] | 28 | 5 x 31 | lose | no |
| layout-pad48-b | parse:twitter.json | 5.17 | 5.20 | 1.009x | [0.995, 1.016] | 0.992..1.020 | [1.004, 1.013] | 7 | 5 x 31 | indistinguishable | no |
| layout-pad48-b | parse:update-center.json | 4.29 | 4.67 | 1.092x | [1.075, 1.098] | 1.073..1.098 | [1.082, 1.096] | 16 | 5 x 31 | win | yes |
| layout-pad48-b | serde:user_records_10MB | 2.49 | 2.21 | 0.886x | [0.872, 0.901] | 0.872..0.909 | [0.877, 0.895] | 20 | 5 x 31 | lose | no |
| layout-pad48-b | write:canada.json | 1.66 | 1.57 | 0.946x | [0.941, 0.949] | 0.941..0.955 | [0.944, 0.947] | 9 | 5 x 31 | lose | no |
| layout-pad48-b | write:citm_catalog.json | 17.04 | 15.67 | 0.920x | [0.916, 0.922] | 0.916..0.922 | [0.918, 0.921] | 30 | 5 x 31 | lose | no |
| layout-pad48-b | write:github_events.json | 10.28 | 12.24 | 1.194x | [1.186, 1.202] | 1.176..1.207 | [1.191, 1.197] | 5 | 5 x 31 | win | yes |
| layout-pad48-b | write:gsoc-2018.json | 6.86 | 13.94 | 2.033x | [2.014, 2.046] | 2.010..2.046 | [2.020, 2.043] | 18 | 5 x 31 | win | yes |
| layout-pad48-b | write:mesh.json | 2.24 | 2.02 | 0.904x | [0.897, 0.914] | 0.896..0.920 | [0.901, 0.907] | 12 | 5 x 31 | lose | no |
| layout-pad48-b | write:records.json | 4.22 | 3.32 | 0.782x | [0.779, 0.784] | 0.779..0.784 | [0.780, 0.783] | 28 | 5 x 31 | lose | no |
| layout-pad48-b | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.454x | [1.450, 1.457] | 1.450..1.456 | [1.450, 1.457] | 8 | 5 x 31 | win | yes |
| layout-pad48-b | write:tiny_objects.json | 2.87 | 2.56 | 0.900x | [0.895, 0.905] | 0.894..0.904 | [0.896, 0.904] | 19 | 5 x 31 | lose | no |
| layout-pad48-b | write:twitter.json | 9.23 | 11.64 | 1.260x | [1.254, 1.267] | 1.252..1.275 | [1.257, 1.262] | 8 | 5 x 31 | win | yes |
| layout-pad48-b | write:update-center.json | 7.43 | 10.27 | 1.379x | [1.371, 1.390] | 1.370..1.395 | [1.376, 1.385] | 24 | 5 x 31 | win | yes |

Geometric mean of ratios, layout-pad0-a (supplementary only): 1.129x over 21 workloads
Geometric mean of ratios, layout-pad0-b (supplementary only): 1.117x over 21 workloads
Geometric mean of ratios, layout-pad16-a (supplementary only): 1.118x over 21 workloads
Geometric mean of ratios, layout-pad16-b (supplementary only): 1.113x over 21 workloads
Geometric mean of ratios, layout-pad32-a (supplementary only): 1.120x over 21 workloads
Geometric mean of ratios, layout-pad32-b (supplementary only): 1.113x over 21 workloads
Geometric mean of ratios, layout-pad48-a (supplementary only): 1.115x over 21 workloads
Geometric mean of ratios, layout-pad48-b (supplementary only): 1.121x over 21 workloads

Build-to-build (code layout) spread: the same source, built with different code placements.

| Workload | Builds | Median ratio, lowest build | Highest build | Spread (max/min - 1) | SD of build medians | Mean launch-aware CI half-width |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| parse:canada.json | 8 | 0.996x | 1.010x | 1.4% | 0.0044 | 0.0028 |
| parse:citm_catalog.json | 8 | 0.987x | 0.997x | 1.1% | 0.0037 | 0.0049 |
| parse:github_events.json | 8 | 1.137x | 1.162x | 2.2% | 0.0090 | 0.0050 |
| parse:gsoc-2018.json | 8 | 1.406x | 1.452x | 3.3% | 0.0166 | 0.0128 |
| parse:mesh.json | 8 | 0.987x | 1.040x | 5.4% | 0.0212 | 0.0211 |
| parse:records.json | 8 | 0.746x | 0.771x | 3.4% | 0.0092 | 0.0111 |
| parse:strings_escape_heavy.json | 8 | 3.478x | 3.573x | 2.7% | 0.0305 | 0.0169 |
| parse:tiny_objects.json | 8 | 0.720x | 0.753x | 4.6% | 0.0115 | 0.0090 |
| parse:twitter.json | 8 | 0.988x | 1.013x | 2.6% | 0.0110 | 0.0089 |
| parse:update-center.json | 8 | 1.057x | 1.094x | 3.5% | 0.0154 | 0.0128 |
| serde:user_records_10MB | 8 | 0.860x | 0.907x | 5.5% | 0.0164 | 0.0126 |
| write:canada.json | 8 | 0.943x | 0.956x | 1.3% | 0.0038 | 0.0032 |
| write:citm_catalog.json | 8 | 0.919x | 0.929x | 1.1% | 0.0036 | 0.0033 |
| write:github_events.json | 8 | 1.190x | 1.207x | 1.5% | 0.0070 | 0.0101 |
| write:gsoc-2018.json | 8 | 1.978x | 2.066x | 4.4% | 0.0286 | 0.0144 |
| write:mesh.json | 8 | 0.882x | 0.923x | 4.6% | 0.0122 | 0.0056 |
| write:records.json | 8 | 0.775x | 0.782x | 0.8% | 0.0023 | 0.0028 |
| write:strings_escape_heavy.json | 8 | 1.443x | 1.464x | 1.5% | 0.0062 | 0.0079 |
| write:tiny_objects.json | 8 | 0.896x | 0.947x | 5.7% | 0.0170 | 0.0081 |
| write:twitter.json | 8 | 1.226x | 1.272x | 3.8% | 0.0140 | 0.0065 |
| write:update-center.json | 8 | 1.355x | 1.386x | 2.3% | 0.0096 | 0.0120 |
