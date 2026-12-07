| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |
| p_base | parse:canada.json | 2.24 | 2.20 | 0.981x | [0.979, 0.984] | 0.977..0.985 | [0.980, 0.982] | 15 | 6 x 31 | lose | no |
| p_base | parse:citm_catalog.json | 5.47 | 5.48 | 0.997x | [0.992, 1.001] | 0.988..1.001 | [0.995, 1.000] | 23 | 6 x 31 | indistinguishable | no |
| p_base | parse:github_events.json | 5.32 | 6.10 | 1.147x | [1.138, 1.151] | 1.133..1.152 | [1.145, 1.148] | 14 | 6 x 31 | win | yes |
| p_base | parse:gsoc-2018.json | 5.37 | 7.61 | 1.414x | [1.399, 1.425] | 1.383..1.435 | [1.408, 1.419] | 14 | 6 x 31 | win | yes |
| p_base | parse:mesh.json | 1.96 | 1.93 | 0.979x | [0.974, 0.986] | 0.971..0.990 | [0.978, 0.981] | 18 | 6 x 31 | lose | no |
| p_base | parse:records.json | 2.96 | 2.49 | 0.837x | [0.828, 0.848] | 0.826..0.860 | [0.832, 0.841] | 10 | 6 x 31 | lose | no |
| p_base | parse:strings_escape_heavy.json | 0.31 | 1.12 | 3.593x | [3.551, 3.636] | 3.508..3.666 | [3.574, 3.609] | 22 | 6 x 31 | win | yes |
| p_base | parse:tiny_objects.json | 2.27 | 1.67 | 0.737x | [0.732, 0.743] | 0.732..0.744 | [0.734, 0.740] | 36 | 6 x 31 | lose | no |
| p_base | parse:twitter.json | 5.22 | 5.21 | 0.998x | [0.986, 1.003] | 0.979..1.004 | [0.995, 1.001] | 15 | 6 x 31 | indistinguishable | no |
| p_base | parse:update-center.json | 4.40 | 4.77 | 1.083x | [1.066, 1.091] | 1.050..1.092 | [1.079, 1.086] | 8 | 6 x 31 | win | yes |
| p_base | serde:user_records_10MB | 2.50 | 2.32 | 0.927x | [0.916, 0.941] | 0.902..1.010 | [0.923, 0.934] | 34 | 6 x 31 | lose | no |
| p_base | write:canada.json | 1.65 | 1.65 | 1.000x | [0.997, 1.003] | 0.995..1.004 | [0.998, 1.001] | 23 | 6 x 31 | indistinguishable | no |
| p_base | write:citm_catalog.json | 17.82 | 18.17 | 1.016x | [1.013, 1.019] | 1.010..1.020 | [1.014, 1.018] | 36 | 6 x 31 | win | no |
| p_base | write:github_events.json | 10.16 | 12.53 | 1.231x | [1.224, 1.239] | 1.221..1.239 | [1.228, 1.235] | 16 | 6 x 31 | win | yes |
| p_base | write:gsoc-2018.json | 6.89 | 13.99 | 2.026x | [2.013, 2.040] | 2.003..2.041 | [2.019, 2.040] | 24 | 6 x 31 | win | yes |
| p_base | write:mesh.json | 2.21 | 2.05 | 0.929x | [0.925, 0.934] | 0.921..0.936 | [0.928, 0.931] | 28 | 6 x 31 | lose | no |
| p_base | write:records.json | 4.35 | 3.85 | 0.885x | [0.883, 0.892] | 0.882..0.902 | [0.884, 0.886] | 41 | 6 x 31 | lose | no |
| p_base | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.462x | [1.455, 1.469] | 1.421..1.474 | [1.459, 1.465] | 37 | 6 x 31 | win | yes |
| p_base | write:tiny_objects.json | 2.80 | 3.11 | 1.110x | [1.101, 1.115] | 1.088..1.122 | [1.104, 1.112] | 16 | 6 x 31 | win | yes |
| p_base | write:twitter.json | 9.41 | 12.03 | 1.276x | [1.272, 1.280] | 1.264..1.282 | [1.274, 1.278] | 26 | 6 x 31 | win | yes |
| p_base | write:update-center.json | 7.45 | 9.97 | 1.339x | [1.329, 1.348] | 1.323..1.354 | [1.333, 1.343] | 30 | 6 x 31 | win | yes |
| p_new | parse:canada.json | 2.25 | 2.20 | 0.980x | [0.977, 0.982] | 0.974..0.983 | [0.979, 0.981] | 24 | 6 x 31 | lose | no |
| p_new | parse:citm_catalog.json | 5.41 | 5.44 | 1.009x | [1.000, 1.013] | 0.982..1.015 | [1.007, 1.011] | 34 | 6 x 31 | win | no |
| p_new | parse:github_events.json | 5.27 | 6.12 | 1.164x | [1.159, 1.173] | 1.157..1.178 | [1.161, 1.167] | 9 | 6 x 31 | win | yes |
| p_new | parse:gsoc-2018.json | 5.34 | 7.54 | 1.414x | [1.402, 1.433] | 1.401..1.442 | [1.407, 1.424] | 16 | 6 x 31 | win | yes |
| p_new | parse:mesh.json | 1.98 | 1.93 | 0.974x | [0.972, 0.979] | 0.971..0.980 | [0.973, 0.977] | 23 | 6 x 31 | lose | no |
| p_new | parse:records.json | 2.84 | 2.44 | 0.862x | [0.848, 0.874] | 0.837..0.887 | [0.856, 0.865] | 34 | 6 x 31 | lose | no |
| p_new | parse:strings_escape_heavy.json | 0.31 | 1.14 | 3.646x | [3.625, 3.663] | 3.606..3.667 | [3.629, 3.655] | 17 | 6 x 31 | win | yes |
| p_new | parse:tiny_objects.json | 2.26 | 1.65 | 0.727x | [0.720, 0.736] | 0.677..0.740 | [0.724, 0.730] | 46 | 6 x 31 | lose | no |
| p_new | parse:twitter.json | 5.12 | 5.15 | 1.010x | [0.999, 1.022] | 0.994..1.033 | [1.005, 1.014] | 11 | 6 x 31 | indistinguishable | no |
| p_new | parse:update-center.json | 4.38 | 4.75 | 1.090x | [1.075, 1.102] | 1.073..1.122 | [1.086, 1.093] | 12 | 6 x 31 | win | yes |
| p_new | serde:user_records_10MB | 2.46 | 2.33 | 0.935x | [0.926, 0.946] | 0.919..0.944 | [0.930, 0.944] | 31 | 6 x 31 | lose | no |
| p_new | write:canada.json | 1.65 | 1.66 | 1.001x | [0.999, 1.005] | 0.998..1.011 | [1.000, 1.002] | 24 | 6 x 31 | indistinguishable | no |
| p_new | write:citm_catalog.json | 17.13 | 18.27 | 1.064x | [1.060, 1.067] | 1.056..1.073 | [1.063, 1.065] | 25 | 6 x 31 | win | yes |
| p_new | write:github_events.json | 9.82 | 12.54 | 1.278x | [1.273, 1.287] | 1.272..1.288 | [1.274, 1.281] | 28 | 6 x 31 | win | yes |
| p_new | write:gsoc-2018.json | 6.83 | 13.66 | 2.002x | [1.991, 2.010] | 1.986..2.009 | [1.994, 2.009] | 26 | 6 x 31 | win | yes |
| p_new | write:mesh.json | 2.22 | 2.04 | 0.923x | [0.921, 0.925] | 0.920..0.928 | [0.921, 0.924] | 25 | 6 x 31 | lose | no |
| p_new | write:records.json | 4.20 | 3.85 | 0.915x | [0.912, 0.917] | 0.909..0.923 | [0.913, 0.916] | 41 | 6 x 31 | lose | no |
| p_new | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.472x | [1.465, 1.478] | 1.461..1.482 | [1.470, 1.476] | 23 | 6 x 31 | win | yes |
| p_new | write:tiny_objects.json | 2.68 | 3.10 | 1.159x | [1.130, 1.171] | 1.087..1.174 | [1.150, 1.164] | 22 | 6 x 31 | win | yes |
| p_new | write:twitter.json | 8.95 | 12.02 | 1.342x | [1.340, 1.346] | 1.336..1.347 | [1.340, 1.345] | 18 | 6 x 31 | win | yes |
| p_new | write:update-center.json | 7.08 | 9.99 | 1.410x | [1.404, 1.415] | 1.395..1.419 | [1.406, 1.413] | 33 | 6 x 31 | win | yes |

Geometric mean of ratios, p_base (supplementary only): 1.153x over 21 workloads
Geometric mean of ratios, p_new (supplementary only): 1.171x over 21 workloads
