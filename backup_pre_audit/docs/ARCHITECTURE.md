# System Architecture

## Component Overview

| Module | Responsibility |
|---|---|
| `TimeUtils` (`include/TimeUtils.h`, `src/TimeUtils.cpp`) | Timezone-independent civil calendar math normalized to `Asia/Kolkata` (+05:30 IST). |
| `Json` (`include/Json.h`, `src/Json.cpp`) | Self-contained recursive-descent JSON parser for configuration files. |
| `Config` (`include/Config.h`, `src/Config.cpp`) | Loads and validates `strategy_config.json`, `nifty_config.json`, and `sensex_config.json`. |
| `MarketData` (`include/MarketData.h`, `src/MarketData.cpp`) | CSV ingestion, OHLC validation, sorting, duplicate deduplication, missing-bar detection, and 1m->15m aggregation. |
| `OpeningRange` (`include/OpeningRange.h`, `src/OpeningRange.cpp`) | Tracks `09:15–09:30 IST` opening range with strict completion gating. |
| `FairValueGap` (`include/FairValueGap.h`, `src/FairValueGap.cpp`) | Detects 3-candle FVGs, tracks mitigation, evaluates retest + confirmation, and enforces the 2-entry cap. |
| `Strategy` (`include/Strategy.h`, `src/Strategy.cpp`) | Orchestrates the 4 independent state machines (`BullishBreakout`, `BearishBreakout`, `BullishFailure`, `BearishFailure`) and structural target validation. |
| `OptionsSelector` (`include/OptionsSelector.h`, `src/OptionsSelector.cpp`) | Computes ATM/ITM/OTM strikes, matches historical option chain OHLC, computes Indian F&O charges, or signals `SIGNAL_ONLY_INDEX` fallback. |
| `RiskManager` (`include/RiskManager.h`, `src/RiskManager.cpp`) | Enforces daily loss, max trades/day, consecutive losses, session cutoffs, duplicate-entry protection, and position sizing. |
| `Backtester` (`include/Backtester.h`, `src/Backtester.cpp`) | Chronological event-driven simulation loop with conservative intrabar SL/TP handling. |
| `Analytics` (`include/Analytics.h`, `src/Analytics.cpp`) | Computes aggregate & segmented metrics (CE/PE, NIFTY/SENSEX, Breakout/Failed, 1st/2nd entry, Daily/Monthly) and exports CSV/TXT reports. |
| `BrokerInterface` (`include/BrokerInterface.h`) | Abstract `IBrokerAdapter` and paper `SimulatedBrokerAdapter` decoupling strategy execution from future live brokers. |

## Chronological Event Flow (Per 1-Minute Bar)

1. Check session rollover; force-close any overnight open residue and update `prev_session_high` / `prev_session_low`.
2. If a trade is open and `bar.closeTimestamp() > entry_timestamp`, evaluate index structural SL, option premium SL, targets, conservative intrabar tie-break, and EOD square-off.
3. Feed `bar` into `OrbFvgStrategy::on1mCandle(bar)`:
   - Update `OpeningRangeTracker`.
   - If OR is established and a regime is active, check FVG retests/confirmations and register new post-regime 3-candle FVGs.
   - At 15-minute window boundaries (or when an external 15m bar closes), evaluate 15m breakout / failed-breakout transitions.
4. For each emitted `TradeSignal`:
   - Select option contract via `OptionsSelector`.
   - Validate via `RiskManager::evaluateSignal`.
   - Record either an executed `TradeRecord` or a logged `RejectedSignal`.
