| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |
| scalar | parse:canada.json | 0.77 | 0.41 | 0.527x | [0.516, 0.543] | 0.504..0.555 | [0.518, 0.539] | 4 | 10 x 31 | lose | no |
| scalar | parse:citm_catalog.json | 1.94 | 0.69 | 0.357x | [0.352, 0.361] | 0.339..0.367 | [0.353, 0.361] | 2 | 10 x 31 | lose | no |
| scalar | parse:github_events.json | 1.91 | 0.77 | 0.397x | [0.390, 0.414] | 0.386..0.417 | [0.392, 0.410] | 18 | 10 x 31 | lose | no |
| scalar | parse:gsoc-2018.json | 1.92 | 0.84 | 0.443x | [0.430, 0.454] | 0.409..0.478 | [0.435, 0.452] | 22 | 10 x 31 | lose | no |
| scalar | parse:mesh.json | 0.67 | 0.39 | 0.584x | [0.563, 0.612] | 0.553..0.637 | [0.572, 0.601] | 19 | 10 x 31 | lose | no |
| scalar | parse:records.json | 1.02 | 0.47 | 0.474x | [0.469, 0.483] | 0.462..0.494 | [0.470, 0.481] | 4 | 10 x 31 | lose | no |
| scalar | parse:strings_escape_heavy.json | 0.16 | 0.26 | 1.632x | [1.592, 1.677] | 1.570..1.720 | [1.611, 1.649] | 12 | 10 x 31 | win | yes |
| scalar | parse:tiny_objects.json | 0.75 | 0.35 | 0.479x | [0.469, 0.488] | 0.461..0.493 | [0.474, 0.484] | 24 | 10 x 31 | lose | no |
| scalar | parse:twitter.json | 1.90 | 0.66 | 0.343x | [0.335, 0.353] | 0.329..0.359 | [0.336, 0.349] | 16 | 10 x 31 | lose | no |
| scalar | parse:update-center.json | 1.51 | 0.72 | 0.473x | [0.463, 0.483] | 0.457..0.498 | [0.467, 0.481] | 15 | 10 x 31 | lose | no |
| scalar | serde:user_records_10MB | 0.82 | 0.51 | 0.619x | [0.606, 0.635] | 0.600..0.637 | [0.610, 0.634] | 12 | 10 x 31 | lose | no |
| scalar | write:canada.json | 0.59 | 0.49 | 0.828x | [0.815, 0.843] | 0.792..0.856 | [0.818, 0.839] | 20 | 10 x 31 | lose | no |
| scalar | write:citm_catalog.json | 6.11 | 5.85 | 0.948x | [0.940, 0.965] | 0.937..0.975 | [0.941, 0.958] | 5 | 10 x 31 | lose | no |
| scalar | write:github_events.json | 4.39 | 4.23 | 0.972x | [0.961, 0.988] | 0.920..0.992 | [0.965, 0.983] | 15 | 10 x 31 | lose | no |
| scalar | write:gsoc-2018.json | 2.46 | 1.76 | 0.704x | [0.693, 0.720] | 0.675..0.739 | [0.698, 0.715] | 6 | 10 x 31 | lose | no |
| scalar | write:mesh.json | 0.78 | 0.63 | 0.810x | [0.786, 0.827] | 0.738..0.842 | [0.795, 0.822] | 12 | 10 x 31 | lose | no |
| scalar | write:records.json | 1.44 | 1.24 | 0.836x | [0.820, 0.852] | 0.801..0.864 | [0.824, 0.847] | 3 | 10 x 31 | lose | no |
| scalar | write:strings_escape_heavy.json | 0.18 | 0.21 | 1.163x | [1.137, 1.189] | 1.117..1.202 | [1.148, 1.185] | 8 | 10 x 31 | win | yes |
| scalar | write:tiny_objects.json | 1.00 | 0.87 | 0.883x | [0.872, 0.909] | 0.865..0.952 | [0.878, 0.897] | 17 | 10 x 31 | lose | no |
| scalar | write:twitter.json | 3.83 | 4.19 | 1.099x | [1.087, 1.114] | 1.072..1.127 | [1.091, 1.107] | 5 | 10 x 31 | win | yes |
| scalar | write:update-center.json | 2.88 | 3.26 | 1.140x | [1.116, 1.157] | 1.097..1.171 | [1.123, 1.155] | 14 | 10 x 31 | win | yes |
| simd | parse:canada.json | 0.77 | 0.71 | 0.918x | [0.889, 0.958] | 0.875..0.978 | [0.897, 0.940] | 5 | 10 x 31 | lose | no |
| simd | parse:citm_catalog.json | 1.93 | 1.71 | 0.892x | [0.870, 0.911] | 0.866..0.924 | [0.872, 0.907] | 2 | 10 x 31 | lose | no |
| simd | parse:github_events.json | 1.86 | 2.00 | 1.064x | [1.026, 1.097] | 0.983..1.119 | [1.035, 1.089] | 9 | 10 x 31 | win | yes |
| simd | parse:gsoc-2018.json | 1.85 | 2.48 | 1.323x | [1.286, 1.367] | 1.276..1.385 | [1.296, 1.352] | 21 | 10 x 31 | win | yes |
| simd | parse:mesh.json | 0.69 | 0.63 | 0.912x | [0.870, 0.943] | 0.831..0.958 | [0.879, 0.935] | 11 | 10 x 31 | lose | no |
| simd | parse:records.json | 1.00 | 0.75 | 0.771x | [0.759, 0.787] | 0.756..0.811 | [0.762, 0.782] | 20 | 10 x 31 | lose | no |
| simd | parse:strings_escape_heavy.json | 0.15 | 0.50 | 3.109x | [3.019, 3.182] | 2.677..3.209 | [3.058, 3.169] | 23 | 10 x 31 | win | yes |
| simd | parse:tiny_objects.json | 0.76 | 0.53 | 0.685x | [0.662, 0.705] | 0.632..0.757 | [0.671, 0.698] | 15 | 10 x 31 | lose | no |
| simd | parse:twitter.json | 1.89 | 1.71 | 0.898x | [0.877, 0.936] | 0.856..0.953 | [0.881, 0.933] | 10 | 10 x 31 | lose | no |
| simd | parse:update-center.json | 1.48 | 1.53 | 1.037x | [1.020, 1.067] | 1.004..1.080 | [1.022, 1.057] | 11 | 10 x 31 | win | no |
| simd | serde:user_records_10MB | 0.82 | 0.78 | 0.944x | [0.926, 0.981] | 0.915..1.018 | [0.931, 0.964] | 10 | 10 x 31 | lose | no |
| simd | write:canada.json | 0.59 | 0.53 | 0.896x | [0.871, 0.930] | 0.842..0.945 | [0.877, 0.922] | 14 | 10 x 31 | lose | no |
| simd | write:citm_catalog.json | 6.24 | 5.90 | 0.947x | [0.934, 0.960] | 0.928..0.972 | [0.938, 0.953] | 7 | 10 x 31 | lose | no |
| simd | write:github_events.json | 4.26 | 4.92 | 1.160x | [1.143, 1.177] | 1.139..1.197 | [1.145, 1.174] | 9 | 10 x 31 | win | yes |
| simd | write:gsoc-2018.json | 2.45 | 5.29 | 2.158x | [2.134, 2.191] | 2.102..2.207 | [2.143, 2.175] | 19 | 10 x 31 | win | yes |
| simd | write:mesh.json | 0.77 | 0.73 | 0.945x | [0.919, 0.974] | 0.901..0.989 | [0.922, 0.962] | 12 | 10 x 31 | lose | no |
| simd | write:records.json | 1.42 | 1.22 | 0.829x | [0.814, 0.850] | 0.805..0.868 | [0.819, 0.842] | 4 | 10 x 31 | lose | no |
| simd | write:strings_escape_heavy.json | 0.18 | 0.26 | 1.429x | [1.395, 1.485] | 1.378..1.504 | [1.407, 1.477] | 21 | 10 x 31 | win | yes |
| simd | write:tiny_objects.json | 0.99 | 0.90 | 0.929x | [0.913, 0.943] | 0.896..0.969 | [0.918, 0.937] | 10 | 10 x 31 | lose | no |
| simd | write:twitter.json | 3.85 | 4.75 | 1.234x | [1.222, 1.250] | 1.215..1.254 | [1.226, 1.245] | 17 | 10 x 31 | win | yes |
| simd | write:update-center.json | 2.89 | 3.89 | 1.329x | [1.300, 1.371] | 1.247..1.399 | [1.319, 1.353] | 25 | 10 x 31 | win | yes |

Geometric mean of ratios, scalar (supplementary only): 0.683x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.085x over 21 workloads
