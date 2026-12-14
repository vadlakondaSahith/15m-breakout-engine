# Backtesting Guide

## 1. Pre-Flight Checklist
1. Verify JSON settings via:
   ```powershell
   .\build\bin\trading_system.exe --validate
   ```
2. Audit data quality (missing bars, duplicates, synthetic flags):
   ```powershell
   .\build\bin\trading_system.exe --load-data ALL
   ```

## 2. Configuring Key Parameters (`config/strategy_config.json`)

- **Option SL & Target**:
  - `stops_and_targets.option_sl_points`: Default `7.5` (points on option premium).
  - `stops_and_targets.option_target_points`: Default `12.5` (points on option premium).
- **Target Policy (`stops_and_targets.target_policy`)**:
  - `OPTION_PREMIUM_PRIORITY`: Exit when option premium target is reached (logs conflict if index structural target already passed or unreached).
  - `INDEX_STRUCTURAL_PRIORITY`: Exit when previous-session high/low (`PDH`/`PDL`) is reached.
  - `FIRST_TARGET_WINS`: Exit on whichever target triggers first.
  - `REQUIRE_BOTH_TARGETS`: Hold until both targets have been reached (stop losses remain active).
- **Position Sizing (`risk.position_sizing_mode`)**:
  - `FIXED_LOTS`: Uses `risk.fixed_lots`.
  - `RISK_PER_TRADE`: Computes `floor(risk_per_trade / (option_sl_points * lot_size))`, capped at `risk.max_lots`.
- **Failed Breakout (`failed_breakout`)**:
  - `enable_failed_breakout`: `true` / `false`.
  - `failure_condition`: `STOP_LOSS_EXECUTED` (strict) or `ANY_NET_LOSS_EXIT`.

## 3. Interpreting Output Reports
- **Options-Backed vs Signal-Only**:
  - `OPTIONS_PREMIUM` trades display gross INR, brokerage/STT/exchange/GST/stamp charges, net INR, and option points.
  - `SIGNAL_ONLY_INDEX` trades display underlying index points only (`net_pnl_inr = 0`) so units are never conflated.
- **Simulation Integrity Counters**:
  - `Target Conflicts Reported`: Number of trades where one target triggered while the other differed.
  - `Conservative Intrabar SL Assumptions`: Number of trades where both SL and target were touched inside the same 1m bar and SL was conservatively assumed to fill first.
- **Synthetic Data Warning**:
  - Any run touching synthetic CSVs displays a prominent warning banner in both console output and exported files. Never treat synthetic results as live trading expectancy.
