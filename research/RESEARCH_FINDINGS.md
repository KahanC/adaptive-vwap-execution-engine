# Adaptive VWAP Execution: Research Findings

## 1. Research objective

Investigate whether a causal adaptive VWAP execution policy
can improve the trade-off between implementation shortfall,
inventory completion, and execution tail risk relative to
conventional VWAP under stochastic market conditions.

## 2. Experimental methodology

The execution engine is implemented in C++17 and evaluated
using reproducible synthetic market simulations.

The experimental framework incorporates:

- Geometric Brownian motion price dynamics
- Intraday volume seasonality
- Stochastic liquidity and spread dynamics
- EWMA volatility estimation
- Regime transitions and liquidity shocks
- Participation-rate constraints
- Transaction fees and square-root market impact
- Residual-adjusted implementation shortfall
- Causal decision-making without future market information

Five market environments are evaluated: normal, volatile,
illiquid, stressed, and dynamic stress.

Buy and sell executions share matched simulated market paths.

## 3. Strategy enhancement

The original causal adaptive VWAP policy was extended with:

1. Explicit cumulative inventory-deficit feedback.
2. Progressive execution urgency.
3. Configurable urgency curvature.

The enhancements are backward-compatible when their
coefficients are disabled.

The primary candidate, configuration 229, uses:

| Parameter | Value |
|---|---:|
| Liquidity sensitivity | 0.5 |
| Volatility sensitivity | 0 |
| Reference liquidity | 200 |
| Inventory feedback | 16 |
| Progressive urgency | 16 |
| Urgency power | 0.5 |
| Minimum market adjustment | 0.25 |
| Maximum market adjustment | 2 |
| Terminal urgency | Enabled |

## 4. Research protocol

Development, validation, and final held-out experiments use
non-overlapping seed populations.

| Phase | First seed | Seed count |
|---|---:|---:|
| Enhanced development | 100000 | 1000 |
| Independent validation | 200000 | 5000 |
| Final held-out | 300000 | 10000 |

The enhanced development and boundary refinement experiments
evaluated 246 unique causal candidate configurations.

The final shortlist contains nine causal candidates and
two control strategies.

Parameters and statistical methodology were frozen before
independent validation. No subsequent parameter tuning
was performed.

The primary selection objective is:

J = E[IS] + 100 E[excess residual fraction]
    + 0.05 mean(stratified CVaR95)

Implementation shortfall is measured in basis points.
Excess residual inventory excludes the unavoidable residual
implied by realized execution capacity.

The objective coefficients are illustrative research
preferences rather than empirically calibrated trading costs.

## 5. Final held-out results

The final experiment contains 10,000 independent seed
identifiers, 50,000 simulated market paths, and 1,100,000
strategy evaluations.

| Metric | VWAP | Enhanced causal VWAP |
|---|---:|---:|
| Mean implementation shortfall (bps) | 9.491351 | 9.845598 |
| Completion (%) | 80.906384 | 81.247096 |
| Mean excess residual shares | 175.14450 | 4.78858 |
| Mean stratified CVaR95 (bps) | 348.739837 | 289.260312 |
| Risk-adjusted objective | 27.278632 | 24.318191 |

Relative to conventional VWAP, the primary candidate achieves:

- 10.85% lower risk-adjusted objective.
- 97.27% lower avoidable residual inventory.
- 17.06% lower mean stratified CVaR95.
- 0.340712 percentage-point higher completion.
- 0.354247 bps higher mean implementation shortfall.

The primary candidate therefore improves the specified
risk-adjusted trade-off rather than minimizing mean
implementation shortfall alone.

## 6. Statistical inference

Paired bootstrap inference preserves matched seed structure.

The primary held-out objective difference is:

- Estimate: -2.96044129
- 95% confidence interval: [-3.03894371, -2.88374189]
- One-sided bootstrap p-value: 0.00049975
- Holm-adjusted secondary p-value: 0.00499750

The bootstrap uses 2,000 replications. The reported primary
p-value reaches the resolution limit of the finite-replication
estimator and should not be interpreted as an exact p-value.

Configurations 120, 55, and 52 demonstrate statistically
significant joint improvements in mean implementation
shortfall, completion, and CVaR95 relative to VWAP under
the specified dominance testing procedure.

These findings replicate across independent validation
and final held-out experiments.

Configuration 117 does not establish statistical dominance
at the specified significance level.

## 7. Market regime dependence

Primary candidate objective differences relative to VWAP:

| Environment | Objective difference |
|---|---:|
| Normal | -1.496023 |
| Volatile | -4.549165 |
| Illiquid | +0.003046 |
| Stressed | -0.037994 |
| Dynamic stress | -8.722069 |

Negative differences favor the enhanced strategy.

The strongest improvement occurs under dynamic stress.
The illiquid environment exhibits marginal deterioration.

The strategy is therefore not universally superior.

## 8. Generalization and robustness

The primary candidate ranks first under the specified
objective in development, independent validation, and
final held-out testing.

Configurations 217 and 247 achieve nearly identical
objective values, suggesting a region of similar performance
within the tested parameter grid.

The small differences between leading candidates do not
establish statistically significant superiority of
configuration 229 over those alternatives.

No claim of global parameter optimality is made.

## 9. Computational performance

Final held-out simulation on an Apple M1 MacBook Air:

- Four execution workers
- 1,100,000 strategy evaluations
- 18.2544 seconds total simulation and export runtime
- Approximately 60,260 evaluations per second
- Approximately 20.45 MiB maximum resident memory
- 59.74 seconds for statistical analysis

Performance measurements are hardware- and
environment-dependent.

## 10. Limitations

- Market dynamics are synthetic rather than empirically
  calibrated to historical order-book data.
- Market impact is modeled rather than observed.
- The selection objective uses illustrative penalty weights.
- Equal weighting of regimes does not represent empirical
  market regime probabilities.
- Buy/sell averaging reduces directional price-risk variation
  and can produce narrow aggregate confidence intervals.
- Mean stratified CVaR is not the CVaR of a pooled distribution.
- Bootstrap inference is approximate and conditional on
  the simulation design.
- Statistical dominance candidates exhibit economically
  small improvements in average implementation shortfall.
- Parameter selection is restricted to the tested grid.
- No claims of live trading profitability, production
  readiness, or real-world execution superiority are made.

## 11. Conclusion

Inventory-deficit feedback and progressive execution urgency
substantially improve the original causal adaptive VWAP
policy within the simulated execution framework.

The enhanced primary policy demonstrates a reproducible
improvement in the predefined risk-adjusted objective,
with substantially reduced avoidable inventory and
execution tail risk at a modest mean-cost premium.

Alternative configurations demonstrate statistically
significant joint improvements across all three execution
objectives.

These findings motivate further evaluation using empirical
market microstructure data and realistic execution models.
