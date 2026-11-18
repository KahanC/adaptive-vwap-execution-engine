# Adaptive VWAP Execution Engine

A C++17 quantitative trading execution simulator designed to evaluate
TWAP, VWAP, and volatility-adaptive VWAP execution strategies.

## Objectives

- Simulate institutional parent-order execution.
- Implement and compare TWAP, VWAP, and adaptive VWAP scheduling.
- Model liquidity constraints, transaction costs, and market impact.
- Evaluate implementation shortfall, slippage, and execution quality.
- Produce reproducible experiments and quantitative performance reports.

## Technology

- C++17: Core execution engine and simulation
- CMake: Build configuration
- CTest: Automated testing
- Python: Supporting statistical analysis and visualization
- R: Optional time-series research

## Build

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
cmake --build build
./build/execution_engine


## Run Tests

```sh
ctest --test-dir build --output-on-failure
```

## Status

Stage 1 complete: C++ build system and initial automated test.
Trading algorithms and market simulation are under development.
