# Engine Audit Report (`docs/ENGINE_AUDIT.md`)

**Audit Date**: 2026-12-14  
**Scope**: Full source code, header, build system, configuration, test suite, and reporting audit of `G:\nifty`.  
**Pre-Audit Backup**: Preserved in `backup_pre_audit/`.

---

## Audit Summary

All source files (`src/`), headers (`include/`), tests (`tests/`), configurations (`config/`), build scripts (`Makefile`, `CMakeLists.txt`), sample data (`data/sample/`), and existing reports (`reports/`) were inspected. Eight substantive defects/risks were identified across FVG confirmation handling, options contract selection, missing option candle handling, historical contract specifications, build system consistency, strategy 15m gap flushing, data validation, and analytics reporting.

---

## Detailed Findings

### Issue 1: Failed Confirmation Candle Reused as Fresh Retest Candle
- **File**: `src/FairValueGap.cpp`
- **Function**: `FvgTracker::processBarForConfirmations()` (lines 98–135)
- **Existing Behavior**: When `fvg.awaiting_confirmation` is `true` and the immediately following 1-minute candle fails directional confirmation (e.g., red candle for a bullish FVG, or non-adjacent candle), `fvg.awaiting_confirmation` is reset to `false` on line 118, and execution falls straight through to line 128 (`if (!confirmed_on_this_bar && fvg.containsClose(bar.close))`), which sets `fvg.awaiting_confirmation = true` on that exact same failed confirmation candle if its close happens to lie inside the FVG zone.
- **Why Incorrect / Risky**: Violates the strategy confirmation rule. A failed confirmation candle ends the current retest attempt and must NOT be promoted into a fresh retest candle for the next bar; otherwise a sequence `retest -> red candle inside FVG -> green candle` triggers an unintended entry.
- **Required Correction**: Record `bool was_awaiting = fvg.awaiting_confirmation;` prior to clearing it. Only permit `fvg.containsClose(bar.close)` to start a fresh retest attempt if `!was_awaiting && !confirmed_on_this_bar`. Later candles (`bar_idx >= failed_confirm_idx + 1`) may still initiate a genuinely new retest.
- **Verification Test**: Add regression tests for immediate confirmation, invalid confirmation, confirmation two candles later rejected, failed confirmation candle closing inside FVG NOT becoming a new retest, and a subsequent fresh retest succeeding.

### Issue 2: Non-Adjacent Candles Allowed in 3-Candle FVG Detection
- **File**: `src/FairValueGap.cpp`
- **Function**: `FvgTracker::detectAndRegister()` (lines 33–36)
- **Existing Behavior**: Checks `c2.timestamp <= c1.timestamp || c3.timestamp <= c2.timestamp`, which allows candles separated by missing-data gaps (e.g., 5 minutes apart) to form a 3-candle FVG.
- **Why Incorrect / Risky**: A 1-minute Fair Value Gap is defined over three consecutive 1-minute candles (`c1`, `c2`, `c3`). Spanning a missing-bar gap creates spurious FVG zones.
- **Required Correction**: Enforce strict bar-spacing adjacency (`c2.timestamp == c1.timestamp + tf_sec` and `c3.timestamp == c2.timestamp + tf_sec`).
- **Verification Test**: Verify non-adjacent candles across a missing-minute gap do not create an FVG.

### Issue 3: OptionsSelector Lacks Underlying Filtering, Exact Strike Enforcement, Expiry Calendar Accuracy, and Metadata Consistency Checks
- **File**: `src/OptionsSelector.cpp`, `include/OptionsSelector.h`
- **Functions**: `OptionsSelector::loadHistoricalOptions()`, `OptionsSelector::selectContract()`
- **Existing Behavior**:
  1. `loadHistoricalOptions()` ignores `oc.underlying`, allowing contracts from different underlyings (e.g., NIFTY and SENSEX) in a combined CSV to mix, and silently overwrites/ignores conflicting contract metadata for the same `symbol`.
  2. `selectContract()` picks the closest strike (`best_dist = 1e18`) instead of requiring the exact requested `ATM`/`ITM_1`/`ITM_2`/`OTM_1`/`OTM_2` strike, silently selecting an arbitrary strike if the requested strike is missing.
  3. `WEEKLY_NEXT` silently falls back to `exp_list.front()` (`WEEKLY_CURRENT`) if fewer than 2 expiries exist.
  4. `MONTHLY` unconditionally picks `exp_list.back()`, which in a multi-month dataset selects the furthest expiry rather than the active month's monthly expiry!
  5. When `by_symbol_` is non-empty and selection fails (missing contract/entry candle), `Backtester` silently drops down to `SIGNAL_ONLY_INDEX` mode for that trade, hiding missing-option-data gaps inside an options-backed backtest.
- **Why Incorrect / Risky**: Can pick wrong strikes, wrong expiries, wrong underlyings, or silently convert options trades into signal-only trades.
- **Required Correction**:
  1. Filter contracts strictly by `inst_config_.symbol`; treat mismatched/empty underlying safely and detect conflicting metadata per `symbol`.
  2. Validate `strike_step` alignment and require exact match to `target_strike` (never substitute an arbitrary distant strike).
  3. Implement proper date-aware expiry resolution: exclude expired (`expiry < trade_date`), select `WEEKLY_CURRENT` (nearest `>= trade_date`), `WEEKLY_NEXT` (2nd distinct expiry `>= trade_date`, no silent fallback), and `MONTHLY` (last expiry within the earliest non-expired `(year, month)` cycle, or matching configured `expiry_schedule`). Reject selection with explicit diagnostic reason if the required expiry or entry candle is missing.
- **Verification Test**: Unit tests for underlying isolation, conflicting metadata detection, all 5 strike modes (`ATM`, `ITM_1`, `ITM_2`, `OTM_1`, `OTM_2`), missing strike rejection, `WEEKLY_CURRENT`, `WEEKLY_NEXT`, `MONTHLY` in multi-month dataset, expired contract rejection, and missing entry candle.

### Issue 4: Missing Option Candle Handling Reuses Stale `last_known_opt_close`
- **File**: `src/Backtester.cpp`, `include/Backtester.h`, `include/Config.h`, `include/Trade.h`
- **Function**: `Backtester::run()` (lines 70, 119, 140–146, 259, 271, 278, 415)
- **Existing Behavior**: Maintains `last_known_opt_close` and falls back to it whenever `opt_bar == nullptr` (during an open trade, on index structural SL/TP exits, on EOD square-off, or at end-of-data). On intermediate bars with `opt_bar == nullptr`, option SL/TP is skipped silently without recording the missing candle.
- **Why Incorrect / Risky**: Reusing a stale option close creates fabricated executable fills, hides missing market data during open positions, and produces misleading completed P&L even when option SL or target could have been hit during the missing-data window.
- **Required Correction**:
  1. Remove stale `last_known_opt_close` fill substitution completely.
  2. Add configurable `MissingOptionDataPolicy`:
     - `ABORT_BACKTEST` (default for strict validation)
     - `MARK_TRADE_UNRESOLVED`
     - `NEXT_AVAILABLE_VALID_BAR`
  3. Detect and record every missing option timestamp on the trade (`affected_by_missing_data`, `missing_option_timestamps`) and in `BacktestResult::missing_option_events`.
  4. Never compute ordinary completed INR P&L for an `UNRESOLVED` trade; separate `UNRESOLVED` trades from `COMPLETED` trades in `Analytics`.
- **Verification Test**: Tests for missing entry candle, missing candle during open position, missing candle at SL, missing candle at target, missing candle at EOD, `NEXT_AVAILABLE_VALID_BAR` resolution, and `ABORT_BACKTEST` / `MARK_TRADE_UNRESOLVED` reporting.

### Issue 5: Fixed Static Lot Size Without Effective-Dated Historical Contract Specifications
- **File**: `include/Instrument.h`, `src/Config.cpp`, `src/OptionsSelector.cpp`, `src/Backtester.cpp`, `config/nifty_config.json`, `config/sensex_config.json`
- **Component**: `InstrumentConfig`, `RiskManager` sizing call in `Backtester::run()`
- **Existing Behavior**: Uses a single static `lot_size` (`75` for NIFTY, `20` for SENSEX) and `strike_step` across all historical dates.
- **Why Incorrect / Risky**: NSE/BSE periodically revise NIFTY and SENSEX lot sizes (e.g., NIFTY 50 vs 25 vs 75 vs 65 across different regulatory periods). Using a single lot size across multi-period historical data distorts INR P&L, charges, and `RISK_PER_TRADE` lot sizing.
- **Required Correction**: Add `ContractSpecPeriod` (`underlying`, `effective_from`, `effective_to`, `lot_size`, `strike_step`, `expiry_schedule`) to `InstrumentConfig` and JSON configs. Resolve the active specification by `trade_date` in `OptionsSelector` and `Backtester`. If no spec covers `trade_date`, emit a clear warning, flag affected trades/results, and do not invent historical specs.
- **Verification Test**: Multi-date test verifying different historical lot sizes and missing-spec warning.

### Issue 6: Build System C++ Standard Inconsistency (`C++14` vs `C++17`)
- **File**: `Makefile`, `CMakeLists.txt`, `README.md`
- **Existing Behavior**: `CMakeLists.txt` specifies `CMAKE_CXX_STANDARD 17`, whereas `Makefile` uses `-std=c++14`.
- **Why Incorrect / Risky**: Divergent language standards between Make and CMake builds can cause compilation differences across environments.
- **Required Correction**: Standardize `Makefile` to `-std=c++17` to match `CMakeLists.txt` (`C++17`), preserve identical warning flags (`-Wall -Wextra -Wpedantic`) and dependency tracking (`-MMD -MP`), and explicitly document MinGW GCC 6.3.0's C++1z (`__cplusplus = 201500`) behavior and recommended C++17 compiler versions (`GCC 8+`, `Clang 7+`, `MSVC 2019+`).
- **Verification**: Full clean rebuild and test run using `mingw32-make clean && mingw32-make all`.

### Issue 7: Strategy 15m Bucket Flush Timing on Missing 1m Bar & `bars_15m_processed` Counting
- **File**: `src/Strategy.cpp`, `include/Strategy.h`, `src/Backtester.cpp`
- **Function**: `OrbFvgStrategy::on1mCandle()`, `Backtester::run()`
- **Existing Behavior**:
  1. In `OrbFvgStrategy::on1mCandle()`, when `auto_aggregate_15m_` is enabled and the previous 15m bucket's closing 1m bar (e.g., `09:44`) was missing, the previous bucket (`09:30–09:45`) is flushed in Step 2 *after* Step 1 already processed the `09:45` bar under the old regime.
  2. `bars_15m_processed` is only incremented when `use_external_15m == true`, remaining `0` during internal 15m aggregation.
- **Why Incorrect / Risky**: On a missing `xx:44` bar, the `09:45` 1m bar fails to see the completed `09:30–09:45` breakout until `09:46`. Also `bars_15m_processed == 0` misleads report readers.
- **Required Correction**: Flush any completed prior 15m bucket *before* Step 1 processes the new bucket's opening 1m bar, and increment `bars_15m_processed` whenever a 15m bar completes in either mode.
- **Verification Test**: Test missing `09:44` bar still confirms `09:30–09:45` breakout before `09:45` bar's FVG step runs.

### Issue 8: Data Validation & Analytics Separation of Unresolved / Missing-Data Trades
- **File**: `include/Candle.h`, `src/MarketData.cpp`, `include/Analytics.h`, `src/Analytics.cpp`
- **Existing Behavior**:
  1. `OptionCandle::isValid()` allows `0.0` prices and does not check `strike <= 0.0` or `expiry` format.
  2. `AnalyticsEngine` only counts `trades`, without separating `UNRESOLVED` trades, `affected_by_missing_data` trades, or including a dedicated Data Quality summary section.
- **Why Incorrect / Risky**: Zero-priced option candles or invalid strikes pollute option lookups; unresolved trades could skew win rates or trade counts if not separated.
- **Required Correction**: Tighten `OptionCandle::isValid()` (`open > 0`, `strike > 0`, valid `YYYY-MM-DD` expiry if non-empty), detect option metadata inconsistencies during load, and update `AnalyticsEngine` + CSV/TXT reports to separate Completed vs Rejected vs Unresolved vs Missing-Data-Affected trades alongside a dedicated Data Quality section.
- **Verification Test**: Tests for invalid option metadata/zero prices and unresolved trade analytics separation.
