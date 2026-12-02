# Reproducibility Guide

This guide describes how to build, validate and reproduce
the execution research framework.

All commands are intended to be executed from the
repository root unless otherwise stated.

## 1. Reproducibility levels

| Level | Purpose |
|---|---|
| Engineering verification | Build and validate the execution engine |
| Frozen research reproduction | Reproduce independent validation and held-out experiments |
| Development reconstruction | Reconstruct the parameter exploration and selection process |
| Publication reproduction | Regenerate scientific visualization assets |

The archived research summaries and publication figures
are included in the repository.

Large raw simulation datasets are generated locally
and excluded from version control.

## 2. Software requirements

- A C++17-compatible compiler.
- CMake.
- Git.
- Python 3.11.
- Python virtual-environment support.
- Sufficient disk space for generated research datasets.

The original development environment used an Apple M1
system with Apple Clang and Python 3.11.

The continuous integration configuration targets
Linux and macOS.

Exact floating-point and stochastic reproducibility
across different compiler and standard-library
implementations is not guaranteed.

## 3. Python environment

Create an isolated research environment:

```bash
python3.11 -m venv .venv
source .venv/bin/activate

python -m pip install --upgrade pip
python -m pip install -r research/requirements-lock.txt
python -m pip check
```

The dependency lock records the Python package versions
used by the research environment.

## 4. Build the C++ engine

### Release build with regression tests

```bash
cmake -S . -B build-release \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=ON

cmake --build build-release --parallel 4

ctest --test-dir build-release --output-on-failure
```

### Debug build

```bash
cmake -S . -B build \
    -DCMAKE_BUILD_TYPE=Debug \
    -DBUILD_TESTING=ON

cmake --build build --parallel 4

ctest --test-dir build --output-on-failure
```

### Production-only build

```bash
cmake -S . -B build-production \
    -DCMAKE_BUILD_TYPE=Release \
    -DBUILD_TESTING=OFF

cmake --build build-production --parallel 4
```

The production configuration builds the research
executables without regression-test executables.

## 5. Engineering verification

Run the Python regression suite:

```bash
python -m pytest -q
```

Verify the frozen research provenance:

```bash
python scripts/validate_source_provenance.py
```

Validate publication SVG assets:

```bash
python scripts/normalize_svg.py --check
```

The source provenance verifier requires the historical
Git objects referenced by the provenance record.

Use a full Git clone rather than a shallow clone
when performing this verification.

The original local regression checkpoint contains
28 C++ tests and 33 Python tests.

## 6. Quick Monte Carlo verification

A small experiment can validate the complete execution
and export pipeline without reproducing the full research.

```bash
./build-release/monte_carlo_engine \
    --seeds 32 \
    --first-seed 900000 \
    --workers 4 \
    --output-dir results/reproduction_smoke

python scripts/validate_monte_carlo.py \
    results/reproduction_smoke
```

This experiment generates 160 market paths and
1,280 strategy evaluations.

The smoke-test seed population is separate from
the development, validation and held-out populations.

### Serial and parallel consistency

```bash
./build-release/monte_carlo_engine \
    --seeds 32 \
    --first-seed 900000 \
    --workers 1 \
    --output-dir results/reproduction_serial

cmp \
    results/reproduction_smoke/monte_carlo_results.csv \
    results/reproduction_serial/monte_carlo_results.csv
```

Under the same toolchain, both executions should
produce identical observation CSV files.

Runtime and worker-count metadata may differ.

## 7. Baseline Monte Carlo research

The baseline research compares TWAP, conventional VWAP,
offline adaptive VWAP and original causal adaptive VWAP.

```bash
./build-release/monte_carlo_engine \
    --seeds 10000 \
    --first-seed 100000 \
    --workers 4 \
    --output-dir results/reproduction_baseline

python scripts/validate_monte_carlo.py \
    results/reproduction_baseline

python research/analyze_baseline.py \
    results/reproduction_baseline

python research/analyze_paired.py \
    results/reproduction_baseline

python research/analyze_tail_risk.py \
    results/reproduction_baseline \
    --bootstrap 2000

python research/analyze_completion.py \
    results/reproduction_baseline
```

The baseline experiment contains 50,000 market paths
and 400,000 strategy evaluations.

The analytical pipeline derives execution metrics,
paired comparisons, tail-risk statistics and
completion-penalty sensitivity results.

## 8. Development parameter exploration

### Initial parameter sweep

```bash
./build-release/parameter_sweep

python research/analyze_sensitivity.py \
    results/stage8_sensitivity
```

### Enhanced causal execution development

```bash
./build-release/enhanced_parameter_sweep

python research/analyze_enhanced.py \
    results/stage8_enhanced_development
```

The initial enhanced development experiment evaluates
197 configurations, including the two benchmark controls.

### Boundary refinement

```bash
./build-release/enhanced_parameter_sweep --refinement
```

The boundary-refinement experiment evaluates 56
configurations, including the benchmark controls.

Across both development phases, the combined archive
contains 248 unique configurations:

- 246 adaptive candidate configurations.
- Conventional VWAP control.
- Original causal execution control.

The archived combined summary preserves the original
development ranking and refinement results.

The original enhanced-development analyzer is specific
to the initial 197-configuration experiment and should
not be applied directly to the refinement dataset.

The refinement executable reproduces the underlying
simulation observations. The original refinement
aggregation procedure is not packaged as a standalone
tracked analysis script.

Consequently, automated reconstruction of the combined
development summary is not currently provided.
The original refinement summaries remain available
in the verified research archive.

Frozen validation and held-out reproduction do not
depend on reconstructing these development summaries.

## 9. Frozen research protocol

The following files define the frozen evaluation:

- [Validation protocol](../research/validation_protocol.json)
- [Frozen shortlist](../research/frozen_shortlist.csv)
- [Historical source fingerprints](../research/held_out_source_fingerprints.json)
- [Post-freeze provenance](../research/post_freeze_changes.json)

The primary candidate and alternative configurations
were selected before independent validation.

Reproducing the frozen research does not require
rerunning parameter optimization.

The seed populations are disjoint:

| Phase | First seed | Last seed |
|---|---:|---:|
| Enhanced development | 100000 | 100999 |
| Independent validation | 200000 | 204999 |
| Final held-out | 300000 | 309999 |

The baseline development study uses a broader
development seed population.

## 10. Independent validation

```bash
./build-release/enhanced_parameter_sweep --validation

python research/analyze_validation.py validation
```

Output directory:

`results/stage8_validation/`

Expected experimental dimensions:

| Quantity | Value |
|---|---:|
| Seeds per environment | 5,000 |
| Market environments | 5 |
| Market paths | 25,000 |
| Trade directions | 2 |
| Strategies | 11 |
| Strategy evaluations | 550,000 |

## 11. Final held-out evaluation

```bash
./build-release/enhanced_parameter_sweep --held-out

python research/analyze_validation.py held_out
```

Output directory:

`results/stage8_held_out/`

Expected experimental dimensions:

| Quantity | Value |
|---|---:|
| Seeds per environment | 10,000 |
| Market environments | 5 |
| Market paths | 50,000 |
| Trade directions | 2 |
| Strategies | 11 |
| Strategy evaluations | 1,100,000 |

The frozen statistical protocol uses 2,000 paired
bootstrap replications.

The analyzer validates the experimental dimensions
and frozen configuration manifest before inference.

### Expected analytical outputs

Both frozen evaluation phases produce:

- `validation_stratified_summary.csv`
- `validation_strategy_summary.csv`
- `validation_paired_bootstrap.csv`
- `validation_dominance_tests.csv`
- `validation_regime_comparisons.csv`

The archived counterparts are available under
[research/archive/](../research/archive/).

## 12. Dataset integrity

The historical dataset checksum manifest is available at
[dataset_checksums.json](../research/archive/dataset_checksums.json).

It records SHA-256 fingerprints and byte counts for
the original enhanced-development, refinement,
validation and held-out datasets.

Archived summary files preserve the original research
outputs without requiring large raw observation
datasets to be tracked in Git.

The original enhanced-development and refinement
observation files together occupy approximately 151 MB.

The original validation and held-out observation files
together occupy approximately 100 MB.

Additional baseline datasets and derived research
artifacts require further disk space.

Checksum mismatches across different toolchains do not
automatically establish a methodological discrepancy.

Numerical results should also be compared against
the archived summaries, experimental dimensions and
documented statistical specification.

The historical checksum manifest must not be overwritten
with fingerprints from subsequent reproduction runs.

## 13. Execution trajectory reproduction

```bash
./build-release/trajectory_export
```

Output directory:

`results/stage9_trajectories/`

The trajectory exporter generates detailed execution
records for normal and dynamic-stress environments,
using five representative strategies per scenario.

These records support the inventory-dynamics and
market-microstructure visualizations.

The trajectory examples are illustrative individual
market paths rather than independent statistical
evidence of strategy superiority.

## 14. Publication assets

The repository contains eleven scientific figures
in PNG, PDF and SVG formats.

All visualization commands must be executed from
the repository root using the module interface.

### 14.1 Archive-only visualization

The following commands require only the tracked
research summaries and Python dependencies:

```bash
python -m research.visualization.plot_overview
python -m research.visualization.plot_optimization
python -m research.visualization.plot_diagnostics
python -m research.visualization.plot_inference
```

These modules regenerate seven publication figures:

| Figure | Research purpose |
|---|---|
| Held-out performance overview | Aggregate execution performance |
| Development parameter sensitivity | Parameter-response relationships |
| Development Pareto optimization | Multi-objective trade-offs |
| Development strategy ablation | Individual policy contributions |
| Development optimization diagnostics | Selection robustness |
| Held-out statistical inference | Matched statistical comparisons |
| Held-out regime robustness | Environment-specific performance |

No raw simulation datasets are required for these
seven figures.

### 14.2 Observation-dependent visualization

The distribution and tail-risk figures require

`results/stage8_held_out/observations.csv`

Generate this dataset using the frozen held-out
experiment described in Section 11 if it does
not already exist.

Then run:

```bash
python -m research.visualization.plot_distributions
```

This regenerates:

- Held-out execution cost distributions.
- Held-out execution tail risk.

### 14.3 Trajectory-dependent visualization

Generate the trajectory datasets described in
Section 13 if they do not already exist.

Then run:

```bash
python -m research.visualization.plot_trajectories
python -m research.visualization.plot_microstructure
```

This regenerates:

- Execution inventory dynamics.
- Dynamic stress microstructure.

### 14.4 Publication integrity

Both figure-export implementations automatically
normalize generated SVG whitespace using the shared
repository normalization utility.

Verify all generated SVG assets:

```bash
python scripts/normalize_svg.py --check
```

The expected publication inventory is eleven figures
in three formats, totaling 33 assets.

Regeneration overwrites the corresponding figure files.
Preserve the original committed figures when comparing
outputs across environments.

Rendering differences can arise from font availability,
Matplotlib versions, platform-specific rendering and
embedded file metadata.

Exact binary equivalence is not required to establish
numerical consistency.

## 15. Output-directory safety

The research executables refuse to overwrite existing
experiment output directories.

If an experiment directory already exists, preserve
or relocate the existing dataset before reproducing
that experiment.

Do not delete the original research datasets merely
to make a reproduction command succeed.

Generated datasets, local build directories and
Python virtual environments are excluded from
version control.

## 16. Continuous integration

The [CI workflow](../.github/workflows/ci.yml) performs
build verification, regression testing, small-scale
integration experiments, deterministic parallel
comparison and research provenance checks.

CI intentionally does not rerun the full development
grid or full held-out statistical experiment.

The original local validation was completed before
publication. Hosted Linux and macOS verification
is a separate publication checkpoint.

## 17. Interpretation and limitations

The framework evaluates execution policies within
a controlled synthetic market environment.

Reproducing the reported results establishes
consistency with the specified simulation and
statistical protocol.

It does not establish real-market execution
superiority, live trading profitability or
global parameter optimality.

See the [mathematical methodology](METHODOLOGY.md),
[software architecture](ARCHITECTURE.md) and
[research findings](../research/RESEARCH_FINDINGS.md)
for further details.
