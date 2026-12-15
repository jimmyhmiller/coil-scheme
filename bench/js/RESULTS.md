# JavaScript benchmark results, December 12, 2026

The last complete correctness run passed all **77 programs** in the JavaScript
profile. Coil won **55 of 70** warmed comparisons against Node v26.5.0 on
Apple Silicon. The machine was busy with other development and test jobs.
Treat close results as ties for practical purposes. These runs predate the
last changes to realm handling and derived constructors.

| Upstream suite | Output verified | Lower warmed median than Node | Median Node time / Coil time |
| --- | ---: | ---: | ---: |
| Scriptc | 56/56 | 38/50 | 1.41× |
| js-compiled | 21/21 | 17/20 | 1.56× |

The [suite manifest](upstream/suites.json) pins the upstream revisions. The
profile excludes 21 programs importing Node built-ins. Warm mode also
excludes five startup programs and two asynchronous programs. Each engine
ran the same ESNext bundle in two processes with four warmups and seven
measured iterations per process. Each iteration had to agree with the
original TypeScript run by Node. Build and startup times are excluded.
The suite ratio is the median of individual Node / Coil time ratios.
Ratios above 1 favor Coil.

## Library workloads and N-body

This separate, earlier run used the [application harness](apps/run.py)
and identical ES2017 bundles on both engines. Each process checked 256
records and ran three warmups and five measured batches. These are medians
over five rounds, with twice the default batch sizes. Coil won **four of ten**
library comparisons. Stable stringify was within 0.02 ms of a tie.
N-body is a separate numerical workload.

| Workload | Coil ms | Node ms | Node / Coil |
| --- | ---: | ---: | ---: |
| diff | 209.503 | 206.121 | 0.984× |
| big.js | 179.996 | 169.343 | 0.941× |
| fast-deep-equal | 128.950 | 125.862 | 0.976× |
| lodash-es | 194.965 | 220.690 | 1.132× |
| marked | 317.733 | 259.947 | 0.818× |
| Zod orders | 168.168 | 219.969 | 1.308× |
| path-to-regexp | 24.776 | 33.299 | 1.344× |
| fast-json-stable-stringify | 206.380 | 206.364 | 1.000× |
| semver | 218.718 | 270.212 | 1.235× |
| js-yaml | 282.506 | 173.930 | 0.616× |
| N-body | 646.647 | 1121.080 | 1.734× |

## Reproducing the runs

Start with the [build instructions](README.md). Run the timing commands
on a quiet machine and keep the complete JSON reports for comparisons.

```sh
bench/js/upstream/setup.sh
python3 bench/js/upstream/run.py all --jobs 3 --build-timeout 180 --timeout 300 --json out/check.json
python3 bench/js/upstream/run.py all --jobs 3 --build-timeout 220 --timeout 600 --batches 2 --warmup 4 --rounds 7 --json out/warm.json
python3 bench/js/apps/run.py all --rounds 5 --scale 2
```

Raw reports on the development Mac are under
`out/js/results/2026-12-12/`. The files are `check.json`, `warm.json` and
`libraries.txt`. Paths in the reports identify temporary build directories.
The tables below retain the complete timings even after cleaning build output.

## Complete warmed run

### scriptc

| Workload | Coil ms | Node ms | Node / Coil |
| --- | ---: | ---: | ---: |
| `dynamic-methods` | 141.815 | 77.743 | 0.548× |
| `template-render` | 76.435 | 57.417 | 0.751× |
| `word-graph` | 361.564 | 274.037 | 0.758× |
| `regex-logs` | 191.743 | 148.248 | 0.773× |
| `catalog-tables` | 119.218 | 96.962 | 0.813× |
| `untyped-handoff` | 14.694 | 12.255 | 0.834× |
| `typed-array-scan` | 771.924 | 647.330 | 0.839× |
| `published-graphs` | 648.034 | 588.315 | 0.908× |
| `untyped-record-probes` | 58.891 | 54.230 | 0.921× |
| `json-records` | 449.929 | 415.209 | 0.923× |
| `regex-replacers` | 618.246 | 578.315 | 0.935× |
| `string-iteration` | 254.897 | 250.713 | 0.984× |
| `region-builds` | 625.432 | 634.951 | 1.015× |
| `handler-tables` | 2640.813 | 2796.883 | 1.059× |
| `dictionary-walks` | 105.284 | 116.047 | 1.102× |
| `optional-fields` | 954.104 | 1077.332 | 1.129× |
| `value-records` | 262.018 | 296.244 | 1.131× |
| `regex-tokenizer` | 2.041 | 2.390 | 1.171× |
| `untyped-validate` | 374.744 | 439.475 | 1.173× |
| `numeric-kernels` | 16.691 | 19.704 | 1.181× |
| `keyed-option-writes` | 874.659 | 1061.875 | 1.214× |
| `functional-pipeline` | 119.941 | 152.733 | 1.273× |
| `number-maps` | 257.309 | 354.866 | 1.379× |
| `optional-child-sets` | 578.988 | 804.137 | 1.389× |
| `class-unions` | 2304.346 | 3211.612 | 1.394× |
| `ast-interp` | 294.869 | 421.267 | 1.429× |
| `index-cursors` | 449.997 | 659.788 | 1.466× |
| `union-node-sets` | 448.901 | 664.716 | 1.481× |
| `typed-array-kernels` | 774.215 | 1183.341 | 1.528× |
| `unicode-lexer` | 65.781 | 101.846 | 1.548× |
| `dynamic-class-tests` | 68.794 | 116.379 | 1.692× |
| `value-objects` | 823.871 | 1502.038 | 1.823× |
| `n-body` | 35.008 | 64.681 | 1.848× |
| `date-math` | 319.657 | 633.657 | 1.982× |
| `cyclic-graphs` | 239.342 | 482.638 | 2.017× |
| `json-unions` | 138.814 | 330.138 | 2.378× |
| `records-sort` | 50.383 | 121.881 | 2.419× |
| `csv-numbers` | 273.690 | 870.047 | 3.179× |
| `alloc-trees` | 176.690 | 585.793 | 3.315× |
| `typed-array-unions` | 134.306 | 451.941 | 3.365× |
| `log-lines` | 436.663 | 1511.701 | 3.462× |
| `record-untyped-writes` | 48.691 | 174.152 | 3.577× |
| `record-boundaries` | 31.118 | 130.002 | 4.178× |
| `validate-errors` | 235.147 | 1119.393 | 4.760× |
| `module-table-reads` | 194.269 | 1278.541 | 6.581× |
| `throw-chains` | 98.585 | 1012.910 | 10.274× |
| `dynamic-properties-json` | 7.421 | 78.684 | 10.604× |
| `typed-array-convert` | 12.168 | 160.111 | 13.158× |
| `layered-errors` | 319.927 | 4321.104 | 13.507× |
| `dynamic-properties` | 6.760 | 105.661 | 15.631× |

### js-compiled

| Workload | Coil ms | Node ms | Node / Coil |
| --- | ---: | ---: | ---: |
| `32-regex` | 3471.936 | 1820.334 | 0.524× |
| `41-closures` | 4422.557 | 3581.691 | 0.810× |
| `20-sieve` | 1829.374 | 1549.143 | 0.847× |
| `15-crc32` | 2381.584 | 2435.258 | 1.023× |
| `40-classes` | 9260.855 | 9809.670 | 1.059× |
| `30-string-build` | 1151.934 | 1310.584 | 1.138× |
| `10-fib` | 1111.008 | 1319.289 | 1.187× |
| `31-json` | 1570.367 | 2216.837 | 1.412× |
| `21-matmul` | 1962.399 | 2873.267 | 1.464× |
| `43-generators` | 2648.477 | 4102.924 | 1.549× |
| `13-nbody` | 1529.909 | 2415.125 | 1.579× |
| `14-spectral-norm` | 1845.287 | 3247.315 | 1.760× |
| `12-mandelbrot` | 2855.066 | 5245.399 | 1.837× |
| `24-map-set` | 1043.495 | 2011.408 | 1.928× |
| `51-pipeline` | 649.489 | 1637.747 | 2.522× |
| `11-loop-sum` | 5413.927 | 21700.887 | 4.008× |
| `23-binary-trees` | 3751.182 | 15324.081 | 4.085× |
| `22-array-sort` | 178.201 | 3538.511 | 19.857× |
| `01-hello` | 0.000 | 0.016 | 42.167× |
| `00-noop` | 0.000 | 0.012 | 95.332× |

## Partial follow-up

After further changes to string, collection and regular expression operations,
a separate run revisited the 15 losses with three processes per engine, four
warmups and nine measured iterations each. It was stopped after 13 cases.
Coil had the lower median on eight. `32-regex` and `41-closures` were
unfinished. The main score uses only the complete run. The separate report
is `partial-rerun.json`.

| Workload | Coil ms | Node ms | Node / Coil |
| --- | ---: | ---: | ---: |
| `regex-logs` | 270.041 | 184.855 | 0.685× |
| `untyped-record-probes` | 184.786 | 146.630 | 0.794× |
| `20-sieve` | 1579.170 | 1359.777 | 0.861× |
| `word-graph` | 742.295 | 676.661 | 0.912× |
| `regex-replacers` | 930.874 | 883.846 | 0.949× |
| `typed-array-scan` | 1459.381 | 1468.103 | 1.006× |
| `published-graphs` | 1348.429 | 1359.062 | 1.008× |
| `catalog-tables` | 374.354 | 385.750 | 1.030× |
| `template-render` | 254.833 | 262.740 | 1.031× |
| `string-iteration` | 676.021 | 733.517 | 1.085× |
| `dynamic-methods` | 119.924 | 172.718 | 1.440× |
| `json-records` | 448.889 | 782.427 | 1.743× |
| `untyped-handoff` | 14.604 | 32.094 | 2.198× |
