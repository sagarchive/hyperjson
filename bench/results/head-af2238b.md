| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |
| scalar | parse:canada.json | 2.24 | 1.22 | 0.546x | [0.545, 0.547] | 0.542..0.549 | [0.546, 0.546] | 78 | 20 x 31 | lose | no |
| scalar | parse:citm_catalog.json | 5.55 | 2.12 | 0.383x | [0.382, 0.383] | 0.379..0.385 | [0.382, 0.383] | 56 | 20 x 31 | lose | no |
| scalar | parse:github_events.json | 5.30 | 2.22 | 0.419x | [0.418, 0.420] | 0.417..0.422 | [0.419, 0.419] | 71 | 20 x 31 | lose | no |
| scalar | parse:gsoc-2018.json | 5.35 | 2.42 | 0.453x | [0.451, 0.454] | 0.448..0.455 | [0.452, 0.454] | 87 | 20 x 31 | lose | no |
| scalar | parse:mesh.json | 1.93 | 1.12 | 0.579x | [0.575, 0.586] | 0.566..0.603 | [0.578, 0.581] | 5 | 20 x 31 | lose | no |
| scalar | parse:records.json | 2.87 | 1.39 | 0.481x | [0.478, 0.484] | 0.466..0.493 | [0.480, 0.482] | 43 | 20 x 31 | lose | no |
| scalar | parse:strings_escape_heavy.json | 0.31 | 0.59 | 1.903x | [1.895, 1.910] | 1.870..1.937 | [1.898, 1.907] | 15 | 20 x 31 | win | yes |
| scalar | parse:tiny_objects.json | 2.36 | 1.14 | 0.480x | [0.477, 0.482] | 0.471..0.492 | [0.479, 0.481] | 84 | 20 x 31 | lose | no |
| scalar | parse:twitter.json | 5.18 | 1.91 | 0.368x | [0.367, 0.369] | 0.364..0.376 | [0.368, 0.368] | 64 | 20 x 31 | lose | no |
| scalar | parse:update-center.json | 4.43 | 2.11 | 0.476x | [0.474, 0.477] | 0.467..0.484 | [0.475, 0.477] | 52 | 20 x 31 | lose | no |
| scalar | serde:user_records_10MB | 2.52 | 1.38 | 0.544x | [0.541, 0.549] | 0.532..0.582 | [0.542, 0.547] | 83 | 20 x 31 | lose | no |
| scalar | write:canada.json | 1.65 | 1.38 | 0.838x | [0.835, 0.842] | 0.831..0.847 | [0.837, 0.839] | 26 | 20 x 31 | lose | no |
| scalar | write:citm_catalog.json | 18.01 | 16.56 | 0.919x | [0.918, 0.920] | 0.911..0.923 | [0.918, 0.919] | 124 | 20 x 31 | lose | no |
| scalar | write:github_events.json | 10.31 | 10.15 | 0.986x | [0.983, 0.989] | 0.979..0.996 | [0.985, 0.987] | 48 | 20 x 31 | lose | no |
| scalar | write:gsoc-2018.json | 6.89 | 4.24 | 0.615x | [0.614, 0.616] | 0.610..0.619 | [0.614, 0.615] | 98 | 20 x 31 | lose | no |
| scalar | write:mesh.json | 2.23 | 1.79 | 0.805x | [0.803, 0.808] | 0.798..0.818 | [0.804, 0.806] | 56 | 20 x 31 | lose | no |
| scalar | write:records.json | 4.35 | 3.31 | 0.761x | [0.760, 0.762] | 0.757..0.773 | [0.760, 0.761] | 79 | 20 x 31 | lose | no |
| scalar | write:strings_escape_heavy.json | 0.37 | 0.44 | 1.171x | [1.165, 1.182] | 1.139..1.247 | [1.168, 1.174] | 67 | 20 x 31 | win | yes |
| scalar | write:tiny_objects.json | 2.99 | 2.70 | 0.895x | [0.891, 0.899] | 0.886..0.924 | [0.893, 0.897] | 127 | 20 x 31 | lose | no |
| scalar | write:twitter.json | 9.27 | 10.15 | 1.095x | [1.092, 1.097] | 1.080..1.101 | [1.093, 1.096] | 64 | 20 x 31 | win | yes |
| scalar | write:update-center.json | 7.46 | 8.39 | 1.122x | [1.116, 1.128] | 1.105..1.143 | [1.120, 1.124] | 43 | 20 x 31 | win | yes |
| simd | parse:canada.json | 2.25 | 2.26 | 1.008x | [1.007, 1.010] | 1.002..1.013 | [1.008, 1.009] | 91 | 20 x 31 | win | no |
| simd | parse:citm_catalog.json | 5.54 | 5.50 | 0.992x | [0.989, 0.996] | 0.976..1.002 | [0.991, 0.994] | 84 | 20 x 31 | lose | no |
| simd | parse:github_events.json | 5.30 | 6.10 | 1.153x | [1.149, 1.157] | 1.145..1.169 | [1.152, 1.155] | 56 | 20 x 31 | win | yes |
| simd | parse:gsoc-2018.json | 5.37 | 7.72 | 1.438x | [1.432, 1.444] | 1.368..1.453 | [1.435, 1.442] | 76 | 20 x 31 | win | yes |
| simd | parse:mesh.json | 1.85 | 1.92 | 1.034x | [1.014, 1.042] | 0.980..1.051 | [1.030, 1.038] | 91 | 20 x 31 | win | no |
| simd | parse:records.json | 2.90 | 2.20 | 0.756x | [0.747, 0.762] | 0.726..0.776 | [0.753, 0.758] | 34 | 20 x 31 | lose | no |
| simd | parse:strings_escape_heavy.json | 0.31 | 1.12 | 3.571x | [3.563, 3.578] | 3.547..3.621 | [3.567, 3.575] | 58 | 20 x 31 | win | yes |
| simd | parse:tiny_objects.json | 2.25 | 1.68 | 0.757x | [0.752, 0.764] | 0.726..0.793 | [0.756, 0.759] | 50 | 20 x 31 | lose | no |
| simd | parse:twitter.json | 5.25 | 5.16 | 0.988x | [0.981, 0.997] | 0.975..1.010 | [0.985, 0.991] | 35 | 20 x 31 | lose | no |
| simd | parse:update-center.json | 4.40 | 4.71 | 1.077x | [1.067, 1.085] | 1.033..1.103 | [1.073, 1.080] | 49 | 20 x 31 | win | yes |
| simd | serde:user_records_10MB | 2.46 | 2.24 | 0.908x | [0.899, 0.924] | 0.884..1.008 | [0.905, 0.916] | 96 | 20 x 31 | lose | no |
| simd | write:canada.json | 1.65 | 1.57 | 0.951x | [0.950, 0.954] | 0.948..0.961 | [0.951, 0.952] | 64 | 20 x 31 | lose | no |
| simd | write:citm_catalog.json | 17.94 | 16.65 | 0.927x | [0.925, 0.929] | 0.921..0.934 | [0.926, 0.928] | 108 | 20 x 31 | lose | no |
| simd | write:github_events.json | 10.17 | 12.27 | 1.206x | [1.203, 1.211] | 1.179..1.246 | [1.205, 1.208] | 77 | 20 x 31 | win | yes |
| simd | write:gsoc-2018.json | 6.93 | 14.23 | 2.056x | [2.050, 2.062] | 2.009..2.065 | [2.053, 2.059] | 79 | 20 x 31 | win | yes |
| simd | write:mesh.json | 2.21 | 2.02 | 0.920x | [0.918, 0.923] | 0.914..0.935 | [0.919, 0.921] | 95 | 20 x 31 | lose | no |
| simd | write:records.json | 4.36 | 3.38 | 0.773x | [0.773, 0.774] | 0.772..0.781 | [0.773, 0.774] | 101 | 20 x 31 | lose | no |
| simd | write:strings_escape_heavy.json | 0.37 | 0.54 | 1.451x | [1.447, 1.453] | 1.409..1.468 | [1.448, 1.452] | 73 | 20 x 31 | win | yes |
| simd | write:tiny_objects.json | 2.82 | 2.69 | 0.945x | [0.941, 0.950] | 0.917..0.976 | [0.943, 0.948] | 106 | 20 x 31 | lose | no |
| simd | write:twitter.json | 9.55 | 11.71 | 1.224x | [1.221, 1.228] | 1.202..1.259 | [1.223, 1.226] | 70 | 20 x 31 | win | yes |
| simd | write:update-center.json | 7.40 | 10.23 | 1.380x | [1.377, 1.387] | 1.358..1.398 | [1.379, 1.384] | 93 | 20 x 31 | win | yes |

Geometric mean of ratios, scalar (supplementary only): 0.685x over 21 workloads
Geometric mean of ratios, simd (supplementary only): 1.127x over 21 workloads
