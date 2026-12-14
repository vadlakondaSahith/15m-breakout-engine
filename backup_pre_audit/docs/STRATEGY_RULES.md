# Strategy Rules & Implementation Specification

## 1. Session & Opening Range (`Asia/Kolkata`)
- Market session: `09:15–15:30 IST` (configurable in `config/strategy_config.json`).
- Opening Range (OR): First completed 15-minute candle (`09:15–09:30 IST`, i.e., 1-minute bars `09:15` through `09:29`).
- Recorded values: `ORH`, `ORL`, `OR Open`, `OR Close`.
- **No Look-Ahead Rule**: OR is marked established only at `09:30:00 IST` (completion of the first 15m candle). No breakout or entry can occur prior to OR completion.

## 2. 15-Minute Breakout Confirmation
- Evaluated strictly when a subsequent 15-minute candle completes (`09:45`, `10:00`, ...).
- **Bullish Breakout**: `candle_15m.close > ORH`. Wick-only excursions (`high > ORH` with `close <= ORH`) are rejected.
- **Bearish Breakout**: `candle_15m.close < ORL`. Wick-only excursions (`low < ORL` with `close >= ORL`) are rejected.

## 3. 1-Minute Fair Value Gap (FVG) Definition
- Uses three consecutive 1-minute candles (`c1`, `c2`, `c3`) created strictly after breakout confirmation:
  - **Bullish FVG**: `c1.high < c3.low` (gap zone `[c1.high, c3.low]`).
  - **Bearish FVG**: `c1.low > c3.high` (gap zone `[c3.high, c1.low]`).
- An FVG is registered only when `c3` closes (`creation_timestamp = c3.closeTimestamp()`).
- Tracked per FVG: creation timestamp, direction, upper/lower boundaries, creation price, mitigation status, first retest timestamp, entry count (`successful_entries`), winning count, and re-entry eligibility.

## 4. Retest, Confirmation & Re-Entry
- **Retest**: A subsequent 1-minute candle enters the FVG and **closes inside** `[lower_boundary, upper_boundary]`. Touching/wicking without closing inside does not qualify.
- **Confirmation**: The **immediately following** 1-minute candle must close in trade direction:
  - Bullish: green candle (`close > open`).
  - Bearish: red candle (`close < open`).
- **Entry**: Executed at the confirmation candle's close.
- **Second Entry (Re-entry)**: Up to **2** entries are allowed from the same FVG even if it was already mitigated by the first trade, provided a fresh valid retest close + confirmation candle occurs. A 3rd entry on the same FVG is strictly blocked.

## 5. Stop Losses, Targets & Conflict Policies
Four levels are tracked independently without inventing any index-to-option point conversion:
1. **Index Structural SL**: Beyond the FVG boundary (`fvg_lower - buffer` for bullish, `fvg_upper + buffer` for bearish).
2. **Option Premium SL**: Configurable (default `7.5` points below option entry).
3. **Option Premium Target**: Configurable (default `12.5` points above option entry).
4. **Previous-Session Structural Target**: Previous trading day's High (`PDH`) for bullish trades, or Previous trading day's Low (`PDL`) for bearish trades. If already passed or on the wrong side of entry (`entry >= PDH` for bullish, `entry <= PDL` for bearish), the setup is rejected.

Supported `target_policy` options:
- `OPTION_PREMIUM_PRIORITY` (default)
- `INDEX_STRUCTURAL_PRIORITY`
- `FIRST_TARGET_WINS`
- `REQUIRE_BOTH_TARGETS`

Whenever one target triggers while the other has not, `target_conflict_detected` is flagged and reported.

## 6. Failed Breakout / Reversal Setup
- Separate state machines are maintained for `BullishBreakout`, `BearishBreakout`, `BullishFailure`, and `BearishFailure`.
- **Bullish Failure**: Requires (1) prior bullish breakout, (2) an actual bullish breakout trade failing per `failure_condition` (`STOP_LOSS_EXECUTED` or `ANY_NET_LOSS_EXIT`), and (3) a subsequent completed 15m candle closing back below `ORH`. Monitors for bearish 1m FVGs -> PE entry.
- **Bearish Failure**: Exact opposite: prior bearish breakout -> trade fails -> completed 15m candle closes back above `ORL` -> monitors for bullish 1m FVGs -> CE entry.
- Superseded breakout regimes are deactivated to prevent contradictory duplicate positions.
