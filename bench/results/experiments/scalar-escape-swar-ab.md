| Build | Workload | yyjson GB/s | hyperjson GB/s | Ratio (median of pairs) | 95% CI, launch-aware | Launch medians (min..max) | 95% CI, flat | Outliers | Launches x pairs | Verdict (launch-aware) | Meets 1.05x |
| --- | --- | ---: | ---: | ---: | --- | --- | --- | ---: | ---: | --- | --- |
| new_scalar | parse:canada.json | 2.23 | 1.20 | 0.537x | [0.536, 0.538] | 0.534..0.542 | [0.536, 0.538] | 14 | 10 x 31 | lose | no |
| new_scalar | parse:citm_catalog.json | 5.53 | 2.12 | 0.383x | [0.383, 0.384] | 0.382..0.385 | [0.383, 0.384] | 13 | 10 x 31 | lose | no |
| new_scalar | parse:github_events.json | 5.30 | 2.23 | 0.420x | [0.419, 0.421] | 0.417..0.422 | [0.420, 0.420] | 18 | 10 x 31 | lose | no |
| new_scalar | parse:gsoc-2018.json | 5.34 | 2.42 | 0.454x | [0.452, 0.455] | 0.450..0.456 | [0.452, 0.455] | 8 | 10 x 31 | lose | no |
| new_scalar | parse:mesh.json | 1.96 | 1.15 | 0.587x | [0.584, 0.592] | 0.580..0.600 | [0.586, 0.588] | 26 | 10 x 31 | lose | no |
| new_scalar | parse:records.json | 2.89 | 1.44 | 0.498x | [0.494, 0.503] | 0.475..0.507 | [0.497, 0.500] | 31 | 10 x 31 | lose | no |
| new_scalar | parse:strings_escape_heavy.json | 0.31 | 0.59 | 1.903x | [1.897, 1.910] | 1.890..1.917 | [1.899, 1.908] | 3 | 10 x 31 | win | yes |
| new_scalar | parse:tiny_objects.json | 2.44 | 1.14 | 0.468x | [0.466, 0.471] | 0.464..0.485 | [0.467, 0.468] | 46 | 10 x 31 | lose | no |
| new_scalar | parse:twitter.json | 5.19 | 1.91 | 0.368x | [0.366, 0.369] | 0.363..0.373 | [0.367, 0.368] | 14 | 10 x 31 | lose | no |
| new_scalar | parse:update-center.json | 4.42 | 2.10 | 0.476x | [0.474, 0.479] | 0.472..0.481 | [0.475, 0.477] | 21 | 10 x 31 | lose | no |
| new_scalar | serde:user_records_10MB | 2.45 | 1.46 | 0.598x | [0.591, 0.605] | 0.586..0.617 | [0.594, 0.602] | 28 | 10 x 31 | lose | no |
| new_scalar | write:canada.json | 1.65 | 1.38 | 0.838x | [0.835, 0.841] | 0.834..0.847 | [0.836, 0.839] | 11 | 10 x 31 | lose | no |
| new_scalar | write:citm_catalog.json | 18.18 | 18.90 | 1.040x | [1.038, 1.042] | 1.036..1.043 | [1.039, 1.041] | 39 | 10 x 31 | win | no |
| new_scalar | write:github_events.json | 10.18 | 12.48 | 1.228x | [1.222, 1.235] | 1.214..1.244 | [1.225, 1.231] | 14 | 10 x 31 | win | yes |
| new_scalar | write:gsoc-2018.json | 6.88 | 9.86 | 1.435x | [1.429, 1.439] | 1.427..1.439 | [1.429, 1.438] | 10 | 10 x 31 | win | yes |
| new_scalar | write:mesh.json | 2.19 | 1.78 | 0.816x | [0.813, 0.818] | 0.811..0.824 | [0.815, 0.817] | 22 | 10 x 31 | lose | no |
| new_scalar | write:records.json | 4.34 | 3.30 | 0.760x | [0.759, 0.761] | 0.758..0.762 | [0.760, 0.761] | 22 | 10 x 31 | lose | no |
| new_scalar | write:strings_escape_heavy.json | 0.37 | 0.58 | 1.582x | [1.577, 1.590] | 1.577..1.599 | [1.578, 1.589] | 2 | 10 x 31 | win | yes |
| new_scalar | write:tiny_objects.json | 2.88 | 3.21 | 1.115x | [1.109, 1.119] | 1.099..1.140 | [1.111, 1.116] | 48 | 10 x 31 | win | yes |
| new_scalar | write:twitter.json | 9.59 | 11.91 | 1.242x | [1.239, 1.245] | 1.236..1.247 | [1.240, 1.242] | 11 | 10 x 31 | win | yes |
| new_scalar | write:update-center.json | 7.47 | 9.75 | 1.305x | [1.301, 1.308] | 1.297..1.314 | [1.303, 1.307] | 41 | 10 x 31 | win | yes |
| old_scalar | parse:canada.json | 2.23 | 1.20 | 0.538x | [0.537, 0.539] | 0.535..0.541 | [0.537, 0.539] | 8 | 10 x 31 | lose | no |
| old_scalar | parse:citm_catalog.json | 5.48 | 2.11 | 0.385x | [0.384, 0.386] | 0.381..0.387 | [0.385, 0.386] | 25 | 10 x 31 | lose | no |
| old_scalar | parse:github_events.json | 5.27 | 2.22 | 0.422x | [0.422, 0.423] | 0.421..0.424 | [0.422, 0.423] | 29 | 10 x 31 | lose | no |
| old_scalar | parse:gsoc-2018.json | 5.35 | 2.42 | 0.454x | [0.453, 0.455] | 0.451..0.455 | [0.453, 0.455] | 13 | 10 x 31 | lose | no |
| old_scalar | parse:mesh.json | 1.90 | 1.15 | 0.605x | [0.592, 0.627] | 0.587..0.636 | [0.601, 0.610] | 0 | 10 x 31 | lose | no |
| old_scalar | parse:records.json | 2.91 | 1.44 | 0.494x | [0.489, 0.500] | 0.485..0.506 | [0.492, 0.496] | 9 | 10 x 31 | lose | no |
| old_scalar | parse:strings_escape_heavy.json | 0.31 | 0.59 | 1.903x | [1.893, 1.908] | 1.891..1.917 | [1.897, 1.906] | 4 | 10 x 31 | win | yes |
| old_scalar | parse:tiny_objects.json | 2.37 | 1.14 | 0.481x | [0.477, 0.484] | 0.468..0.486 | [0.480, 0.482] | 38 | 10 x 31 | lose | no |
| old_scalar | parse:twitter.json | 5.11 | 1.90 | 0.372x | [0.370, 0.373] | 0.367..0.376 | [0.371, 0.372] | 19 | 10 x 31 | lose | no |
| old_scalar | parse:update-center.json | 4.40 | 2.10 | 0.479x | [0.477, 0.481] | 0.476..0.484 | [0.478, 0.480] | 17 | 10 x 31 | lose | no |
| old_scalar | serde:user_records_10MB | 2.48 | 1.47 | 0.592x | [0.587, 0.598] | 0.584..0.600 | [0.589, 0.595] | 40 | 10 x 31 | lose | no |
| old_scalar | write:canada.json | 1.66 | 1.38 | 0.836x | [0.833, 0.838] | 0.832..0.842 | [0.835, 0.837] | 14 | 10 x 31 | lose | no |
| old_scalar | write:citm_catalog.json | 18.10 | 18.92 | 1.045x | [1.044, 1.047] | 1.043..1.047 | [1.044, 1.046] | 39 | 10 x 31 | win | no |
| old_scalar | write:github_events.json | 10.26 | 10.36 | 1.010x | [1.006, 1.015] | 1.001..1.029 | [1.008, 1.013] | 11 | 10 x 31 | win | no |
| old_scalar | write:gsoc-2018.json | 6.88 | 4.24 | 0.615x | [0.613, 0.616] | 0.608..0.618 | [0.614, 0.616] | 21 | 10 x 31 | lose | no |
| old_scalar | write:mesh.json | 2.23 | 1.79 | 0.802x | [0.800, 0.806] | 0.798..0.812 | [0.801, 0.803] | 25 | 10 x 31 | lose | no |
| old_scalar | write:records.json | 4.34 | 3.30 | 0.760x | [0.759, 0.762] | 0.756..0.766 | [0.759, 0.761] | 20 | 10 x 31 | lose | no |
| old_scalar | write:strings_escape_heavy.json | 0.37 | 0.42 | 1.147x | [1.142, 1.155] | 1.135..1.207 | [1.144, 1.149] | 45 | 10 x 31 | win | yes |
| old_scalar | write:tiny_objects.json | 3.02 | 3.20 | 1.059x | [1.057, 1.065] | 1.052..1.073 | [1.057, 1.062] | 52 | 10 x 31 | win | yes |
| old_scalar | write:twitter.json | 9.26 | 10.44 | 1.128x | [1.124, 1.131] | 1.122..1.134 | [1.126, 1.129] | 8 | 10 x 31 | win | yes |
| old_scalar | write:update-center.json | 7.47 | 8.38 | 1.123x | [1.120, 1.126] | 1.116..1.130 | [1.121, 1.125] | 38 | 10 x 31 | win | yes |

Geometric mean of ratios, new_scalar (supplementary only): 0.757x over 21 workloads
Geometric mean of ratios, old_scalar (supplementary only): 0.701x over 21 workloads
