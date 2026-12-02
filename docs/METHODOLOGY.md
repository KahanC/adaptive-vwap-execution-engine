# Mathematical Methodology

## 1. Research problem

Institutional order execution requires balancing transaction
costs, inventory completion, market liquidity and exposure
to adverse price movements.

This project investigates whether a causal adaptive execution
policy can improve this multidimensional trade-off relative
to conventional volume-weighted execution.

The framework is a controlled synthetic-market research
environment, not an empirically calibrated trading system.

## 2. Notation

| Symbol | Definition |
|---|---|
| $Q$ | Parent order quantity |
| $T$ | Number of execution intervals |
| $t$ | Interval index, starting at zero |
| $F_t$ | Cumulative filled quantity before interval $t$ |
| $R_t$ | Remaining inventory before interval $t$ |
| $w_t$ | Historical volume-profile weight |
| $V_t$ | Realized market volume |
| $L_t$ | Realized executable liquidity |
| $\widehat{L}_t$ | Observable liquidity at decision time |
| $\widehat{\sigma}_t$ | Trailing volatility estimate |
| $q_t$ | Requested execution quantity |
| $x_t$ | Realized execution quantity |
| $M_t$ | Market midpoint |
| $s$ | Trade direction: +1 for buys, -1 for sells |
| $\rho$ | Maximum participation rate |

Inventory conservation requires

$$
R_t = Q-F_t.
$$

Following execution,

$$
F_{t+1}=F_t+x_t,
\qquad
R_{t+1}=R_t-x_t.
$$

## 3. Stochastic market environment

### 3.1 Price dynamics

The synthetic midpoint follows a discrete simulation of
geometric Brownian motion:

$$
M_{t+1}
=
M_t\exp\left[
\left(\mu-\frac{\sigma_t^2}{2}\right)\Delta t
+\sigma_t\sqrt{\Delta t}\,Z_t
\right],
\qquad Z_t\sim\mathcal{N}(0,1).
$$

Market regimes alter volatility, volume, liquidity and
spread conditions.

The model isolates execution-policy behavior under
controlled stochastic environments rather than attempting
to forecast security prices.

### 3.2 Intraday microstructure

The market generator incorporates:

- U-shaped historical volume seasonality.
- Stochastic traded-volume innovations.
- Time-varying executable liquidity.
- Volatility- and liquidity-sensitive bid-ask spreads.
- Exponentially weighted volatility estimation.
- Deterministic regime transitions and liquidity shocks.

Five environments are evaluated: normal, volatile,
illiquid, stressed and dynamic stress.

### 3.3 Dynamic stress

The dynamic stress scenario introduces the following
market-session transitions:

| Session minute | Event |
|---:|---|
| 120 | Transition to volatile regime |
| 180 | Transition to stressed regime |
| 180–209 | Liquidity multiplier of 0.10 |
| 210–239 | Liquidity multiplier of 0.50 |
| 270 | Return to normal regime |

These events create a controlled environment for studying
execution behavior under deteriorating and subsequently
recovering market conditions.

## 4. Benchmark execution policies

### 4.1 Time-weighted execution

TWAP distributes the parent quantity approximately
uniformly across the execution horizon:

$$
q_t^{\mathrm{TWAP}}\approx\frac{Q}{T}.
$$

Integer allocation preserves the scheduled parent quantity.

### 4.2 Volume-weighted execution

Conventional VWAP allocates inventory according to the
historical volume profile:

$$
q_t^{\mathrm{VWAP}}
\approx
Q\frac{w_t}{\sum_{j=0}^{T-1}w_j}.
$$

The static schedule uses integer allocations and supports
carry-forward of unfilled scheduled inventory.

### 4.3 Offline adaptive execution

The offline adaptive benchmark adjusts its schedule using
realized market liquidity and volatility.

Because these observations are unavailable before execution,
this policy is explicitly classified as non-causal.

It is a hindsight-informed research comparator, not a
deployable strategy or a guaranteed optimal upper bound.

## 5. Causal adaptive VWAP

Implementation:
[causal_adaptive_vwap.hpp](../include/execution/causal_adaptive_vwap.hpp).

### 5.1 Remaining-inventory allocation

Define the suffix volume weight

$$
S_t=\sum_{j=t}^{T-1}w_j.
$$

The baseline requested quantity is

$$
b_t=R_t\frac{w_t}{S_t}.
$$

Unlike a static schedule, this allocation responds directly
to previously realized execution outcomes.

### 5.2 Observable market adjustment

The adaptive market multiplier is

$$
a_t=
\operatorname{clip}
\left(
\frac{
(\widehat{L}_t/L_{\mathrm{ref}})^\alpha
}{
1+\beta\widehat{\sigma}_t
},
a_{\min},a_{\max}
\right).
$$

Here:

- $\alpha$ controls liquidity sensitivity.
- $\beta$ controls volatility sensitivity.
- $L_{\mathrm{ref}}$ is the reference liquidity.
- $a_{\min}$ and $a_{\max}$ bound the adjustment.

The implementation evaluates the multiplier in log space
before exponentiation and clipping.

### 5.3 Cumulative inventory-deficit feedback

The historical cumulative execution target before
interval $t$ is

$$
F_t^\star
=
Q\left(1-\frac{S_t}{S_0}\right).
$$

The positive inventory deficit is

$$
D_t=\max(0,F_t^\star-F_t).
$$

An additional recovery quantity is introduced:

$$
d_t=\gamma\frac{D_t}{T-t},
$$

where $\gamma$ is the inventory-feedback coefficient.

The feedback term increases requested execution when
realized fills fall behind the historical volume trajectory.

### 5.4 Progressive execution urgency

The urgency multiplier is

$$
u_t=
1+\kappa
\left(\frac{t}{T-1}\right)^p,
\qquad T>1.
$$

The implementation defines progress as one when $T=1$.

The coefficient $\kappa$ controls urgency strength,
while $p$ controls the curvature of the urgency profile.

For positive urgency strength, $p<1$ produces a concave
urgency profile, while $p>1$ concentrates the increase
toward the end of the execution horizon.

### 5.5 Enhanced execution policy

For ordinary intervals with positive observable liquidity
and remaining inventory, the enhanced policy requests

$$
q_t=
\left\lfloor
\min\left(
R_t,\,
b_ta_tu_t+
\gamma\frac{D_t}{T-t}
\right)
\right\rfloor.
$$

The following boundary conditions apply:

- Zero remaining inventory implies zero requested quantity.
- Zero observable liquidity implies zero requested quantity.
- With terminal urgency enabled, the final interval requests
  all remaining inventory if observable liquidity is positive.
- Actual execution remains subject to realized capacity.

Setting $\gamma=\kappa=0$ recovers the original causal
adaptive policy.

### 5.6 Information constraints

The execution decision uses only:

- Previously realized execution feedback.
- Observable market conditions at decision time.
- Trailing volatility estimates.
- Historical volume-profile weights.
- The known execution horizon.

Realized interval liquidity and volume determine subsequent
fills but are not inputs to the preceding decision.

This separation prevents direct look-ahead leakage.

## 6. Execution constraints and transaction costs

### 6.1 Realized execution capacity

The maximum executable quantity in interval $t$ is

$$
C_t=
\min\left(
L_t,\lfloor\rho V_t\rfloor
\right).
$$

Realized execution is bounded by

$$
x_t=\min(q_t,C_t).
$$

For static schedules, the executable request may include
unfilled inventory carried forward from previous intervals.

The causal policy instead updates its remaining inventory
through realized execution feedback.

### 6.2 Temporary market impact

Implementation:
[market_impact.hpp](../include/execution/market_impact.hpp).

The dimensionless square-root impact model is

$$
I_t=
\eta\sigma_t\sqrt{\frac{x_t}{V_t}},
$$

where $\eta$ is the impact coefficient and $\sigma_t$
is the realized interval volatility.

Positive execution requires positive market volume.

The adverse price adjustment per share is

$$
\Delta P_t=M_tI_t.
$$

The corresponding execution price is

$$
P_t=
\begin{cases}
A_t+\Delta P_t,&s=+1,\\
B_t-\Delta P_t,&s=-1,
\end{cases}
$$

where $A_t$ and $B_t$ denote the realized ask and bid.

Impact is temporary and does not permanently alter the
exogenous simulated market path.

### 6.3 Transaction fees

For a constant per-share fee $f$,

$$
C_{\mathrm{fees}}=
f\sum_{t=0}^{T-1}x_t.
$$

## 7. Execution performance metrics

### 7.1 Residual-adjusted implementation shortfall

Implementation:
[benchmark_metrics.hpp](../include/execution/benchmark_metrics.hpp).

Let $P_0$ denote the arrival midpoint and $P_T$ the
terminal midpoint.

Executed shortfall, including transaction fees, is

$$
IS_{\mathrm{exec}}
=
s\sum_{t=0}^{T-1}x_t(P_t-P_0)
+C_{\mathrm{fees}}.
$$

Residual opportunity cost is

$$
IS_{\mathrm{res}}
=
sR_T(P_T-P_0).
$$

Total implementation shortfall in basis points is

$$
IS_{\mathrm{bps}}
=
10^4
\frac{IS_{\mathrm{exec}}+IS_{\mathrm{res}}}{QP_0}.
$$

Lower values indicate better execution outcomes.

Residual inventory is marked to the terminal midpoint.
This is an opportunity-cost convention, not an assumed
forced liquidation at the end of the horizon.

### 7.2 Completion

$$
\mathrm{Completion}
=
\frac{F_T}{Q}.
$$

### 7.3 Capacity-adjusted residual inventory

The maximum ex-post feasible execution quantity is

$$
F_{\max}
=
\min\left(Q,\sum_{t=0}^{T-1}C_t\right).
$$

The unavoidable residual quantity is

$$
R_{\min}=Q-F_{\max}.
$$

Avoidable residual inventory is defined as

$$
R_{\mathrm{excess}}
=
\max(0,R_T-R_{\min}).
$$

Its normalized form is

$$
r_{\mathrm{excess}}
=
\frac{R_{\mathrm{excess}}}{Q}.
$$

This metric distinguishes policy-related underexecution
from residual inventory imposed by aggregate market capacity.

The capacity bound is an ex-post diagnostic and does not
represent information available to the execution policy.

### 7.4 Market VWAP proxy

$$
P_{\mathrm{VWAP}}
=
\frac{\sum_{t=0}^{T-1}M_tV_t}
{\sum_{t=0}^{T-1}V_t}.
$$

This is a volume-weighted midpoint proxy, not observed
transaction-level market VWAP.

## 8. Execution tail risk

For implementation shortfall $X$, upper-tail expected
shortfall at confidence level $c$ is

$$
\mathrm{CVaR}_c(X)
=
\frac{1}{1-c}
\int_c^1 F_X^{-1}(u)\,du.
$$

The research evaluates upper-tail execution costs,
including CVaR at the 95% and 99% confidence levels.

Tail risk is estimated separately for each market
environment and trade direction.

The reported aggregate tail-risk statistic is the
equally weighted mean of the ten stratum-level estimates:

$$
\overline{\mathrm{CVaR}}_{0.95}
=
\frac{1}{10}
\sum_{e=1}^{5}
\sum_{s\in\{-1,+1\}}
\mathrm{CVaR}_{0.95}(X_{e,s}).
$$

This statistic is not the CVaR of the pooled distribution.

## 9. Risk-adjusted selection objective

The predefined objective is

$$
J=
\mathbb{E}[IS_{\mathrm{bps}}]
+
\lambda\mathbb{E}[r_{\mathrm{excess}}]
+
\omega\overline{\mathrm{CVaR}}_{0.95}.
$$

The frozen primary specification uses

$$
\lambda=100,\qquad\omega=0.05.
$$

Lower objective values are preferred.

The penalty and tail-risk weights express illustrative
research preferences rather than empirically calibrated
execution costs or universal investor preferences.

The objective permits a modest increase in mean execution
cost when accompanied by sufficiently large improvements
in completion and tail risk.

## 10. Experimental design

| Parameter | Specification |
|---|---:|
| Parent quantity | 50,000 shares |
| Execution window | [60, 330) |
| Execution intervals | 270 |
| Participation limit | 20% |
| Fee per share | 0.005 |
| Market impact coefficient | 0.5 |
| Market environments | 5 |
| Trade directions | 2 |

Development, independent validation and final held-out
testing use disjoint seed populations.

| Phase | First seed | Seeds per environment |
|---|---:|---:|
| Development | 100000 | 1000 |
| Independent validation | 200000 | 5000 |
| Final held-out | 300000 | 10000 |

Strategies and trade directions share matched simulated
market paths.

The final experiment evaluates eleven frozen strategies
across 50,000 market paths, producing 1,100,000 strategy
evaluations.

Equal weighting across market environments is an
experimental convention, not an estimate of empirical
regime probabilities.

## 11. Statistical inference

The seed identifier is the independent resampling unit.

Matched strategy comparisons preserve the shared market
paths and the dependence between buy/sell observations
and market environments.

The frozen statistical specification includes:

- 2,000 paired bootstrap replications.
- Bootstrap random seed 84721.
- 95% statistical confidence level.
- One-sided improvement tests.
- Holm multiple-testing correction.

The joint dominance procedure evaluates simultaneous
improvements in mean implementation shortfall,
capacity-adjusted residual inventory and CVaR95.

Point-estimate dominance is distinguished from
statistically established dominance.

The finite number of bootstrap replications limits
p-value resolution. Statistical conclusions are
conditional on the synthetic experimental design.

## 12. Frozen primary configuration

| Parameter | Value |
|---|---:|
| Configuration ID | 229 |
| Liquidity sensitivity | 0.5 |
| Volatility sensitivity | 0 |
| Reference liquidity | 200 |
| Inventory feedback | 16 |
| Progressive urgency | 16 |
| Urgency power | 0.5 |
| Minimum adjustment | 0.25 |
| Maximum adjustment | 2 |
| Terminal urgency | Enabled |

The primary configuration was selected during development
and frozen before independent validation.

No parameter tuning was performed after the freeze.

The selected configuration is optimal only in the sense
of its observed ranking under the specified objective
within the evaluated development grid. Global optimality
is not established.

## 13. Research integrity and limitations

The original frozen research fingerprints are retained.

Subsequent build-system and whitespace-only changes are
documented separately in the post-freeze provenance record.

The simulator does not model exchange queue priority,
full limit-order-book dynamics, permanent market impact
or empirically calibrated execution behavior.

The results therefore establish comparative performance
within the specified synthetic environment, not live
trading profitability or real-world execution superiority.

## Related research artifacts

- [Research findings](../research/RESEARCH_FINDINGS.md)
- [Frozen validation protocol](../research/validation_protocol.json)
- [Frozen strategy shortlist](../research/frozen_shortlist.csv)
- [Original source fingerprints](../research/held_out_source_fingerprints.json)
- [Post-freeze provenance](../research/post_freeze_changes.json)
- [Archived research results](../research/archive/)
