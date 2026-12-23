# NIFTY 50 & SENSEX 15-Minute Breakout + 1-Minute FVG Algorithmic Trading System

A modular C++ algorithmic trading research, simulation, and backtesting platform implementing a custom **15-minute Opening Range Breakout (ORB)** and **1-minute Fair Value Gap (FVG)** retest/confirmation strategy for **NIFTY 50** and **BSE SENSEX** options (`CE` / `PE`).

> **Disclaimer**: This is a research and historical simulation platform. It does **not** place real-money orders or connect to live broker execution APIs. Included datasets in `data/sample/` are strictly **synthetic** and exist solely to verify the software pipeline.

---

## Key Features

- **Indian Session & Opening Range Engine (`Asia/Kolkata` / IST)**:
  - Establishes Opening Range (`ORH`, `ORL`, `OR Open`, `OR Close`) strictly after the `09:15–09:30 IST` 15-minute candle completes.
  - Prevents look-ahead bias across 1-minute and 15-minute timeframes.
- **15-Minute Breakout & 1-Minute FVG State Machines**:
  - Bullish breakout (`15m close > ORH`) and Bearish breakout (`15m close < ORL`); wick-only penetrations are ignored.
  - Standard 3-candle Bullish/Bearish FVG detection strictly after `c3` closes and after breakout confirmation.
  - Strict retest (candle closes inside FVG) followed immediately by a directional confirmation candle (green for bullish, red for bearish).
  - **Re-entry Rule**: Up to **2** entries per FVG (even after mitigation), never a 3rd entry.
  - **Symmetric Failed-Breakout Reversal**: Arms only after an actual trade failure (e.g., SL execution) and triggers only after a completed 15m candle closes back inside ORH/ORL.
- **Independent Risk & Target Tracking**:
  - Tracks underlying index structural SL, option-premium SL, option-premium target, and previous-session structural target (`PDH`/`PDL`) separately without silently mixing index points with option points.
  - Configurable target policies (`FIRST_TARGET_WINS`, `OPTION_PREMIUM_PRIORITY`, `INDEX_STRUCTURAL_PRIORITY`, `REQUIRE_BOTH_TARGETS`) with explicit conflict reporting.
  - Conservative intrabar execution assumption (stop loss assumed first if both SL and target trigger inside the same 1-minute bar).
- **Options Handling & Signal-Only Fallback**:
  - Configurable strike selection (`ATM`, `ITM_1`, `ITM_2`, `OTM_1`, `OTM_2`), expiry preference, lot sizes, and Indian F&O charges/slippage.
  - Uses actual historical option OHLC when available; automatically falls back to `SIGNAL_ONLY_INDEX` mode (without fabricating option candles) when options data is absent.
- **Risk Management, Analytics & CLI**:
  - Enforces max daily loss, max trades/day, max consecutive losses, trading-hour cutoffs, EOD square-off, and duplicate-entry protection with logged rejection reasons.
  - Exports readable summaries, trade logs, rejected-signal logs, and daily/monthly CSV performance breakdowns.

---

## Project Structure

```text
├── CMakeLists.txt                  # CMake build configuration (C++17)
├── Makefile                        # GNU Make / MinGW build configuration (C++14+)
├── README.md
├── config/
│   ├── strategy_config.json        # Global strategy, session, FVG, risk & target rules
│   ├── nifty_config.json           # NIFTY 50 instrument specs & data paths
│   └── sensex_config.json          # BSE SENSEX instrument specs & data paths
├── data/
│   ├── sample/                     # Synthetic sample CSVs (pipeline verification only)
│   └── historical/                 # Place real historical CSVs here
├── include/                        # Public C++ headers
├── src/                            # C++ implementation & CLI entry point
├── tests/                          # Automated unit & integration tests
├── reports/                        # Generated backtest reports & logs
└── docs/
    ├── STRATEGY_RULES.md
    ├── ARCHITECTURE.md
    ├── DATA_FORMAT.md
    └── BACKTESTING_GUIDE.md
```

---

## Compiler Requirements & Installation

- **Compiler**:
  - Windows: MinGW `g++` (tested with GCC 6.3.0+ using `-std=c++14`), MSYS2 MinGW64, Clang, or MSVC (VS 2017+).
  - Linux / macOS: `g++` 7+ or `clang++` 5+.
- **Build Tool**: GNU `make` / `mingw32-make`, or `CMake` 3.12+.
- **External Dependencies**: **None** (100% self-contained standard C++ with built-in JSON parser, IST calendar/timezone engine, CSV loader, and test harness).

---

## Build Instructions

### Option A: Using GNU Make / MinGW (`mingw32-make` on Windows, `make` on Linux/macOS)

```powershell
mingw32-make all
```

Artifacts produced:
- `build/bin/trading_system.exe` (CLI application)
- `build/bin/trading_tests.exe` (Automated test runner)

### Option B: Using CMake (C++17)

```bash
cmake -S . -B cmake-build -DCMAKE_BUILD_TYPE=Release
cmake --build cmake-build
ctest --test-dir cmake-build --output-on-failure
```

---

## How to Run the Program

### Interactive Menu (Beginner-Friendly)

Run without arguments to open the interactive menu:

```powershell
.\build\bin\trading_system.exe
```

### Command-Line Flags

```powershell
# Display configured instruments and contract specs
.\build\bin\trading_system.exe --instruments

# Validate JSON configurations
.\build\bin\trading_system.exe --validate

# Load and audit CSV market data (missing bars, duplicates, invalid OHLC)
.\build\bin\trading_system.exe --load-data ALL

# Run NIFTY 50 backtest
.\build\bin\trading_system.exe --backtest NIFTY --export-tag nifty_run

# Run SENSEX backtest
.\build\bin\trading_system.exe --backtest SENSEX --export-tag sensex_run

# Run both NIFTY 50 & SENSEX backtests
.\build\bin\trading_system.exe --backtest ALL --export-tag combined_run

# Run automated unit & integration tests
.\build\bin\trading_system.exe --run-tests
```

---

## Importing Historical Data & Configuring Instruments

1. Place your real historical CSV files under `data/historical/`.
2. See [docs/DATA_FORMAT.md](docs/DATA_FORMAT.md) for the exact index and option-chain CSV column schemas.
3. Update [config/nifty_config.json](config/nifty_config.json) and [config/sensex_config.json](config/sensex_config.json):
   - Set `"lot_size"` to the contract lot size applicable to your historical period (e.g., NIFTY `75`/`25`, SENSEX `20`/`10`).
   - Set `"strike_step"` (`50` for NIFTY, `100` for SENSEX).
   - Set `"data_paths.candles_1m"` to your 1-minute index CSV path.
   - Optionally set `"data_paths.candles_15m"` (if omitted, 15m candles are aggregated chronologically from 1m).
   - Set `"data_paths.options_ohlc"` to your historical options OHLC CSV path (or leave `""` to run in `SIGNAL_ONLY_INDEX` mode).
   - Set `"data_paths.is_synthetic_data": false` for real data.
4. Run `--validate` and `--load-data ALL` to verify data hygiene before backtesting.

---

## Reading Reports

Backtests write outputs to `reports/` (configurable via `data.reports_dir` in [config/strategy_config.json](config/strategy_config.json)):

- `summary_<tag>.txt`: Comprehensive metrics (overall, CE vs PE, NIFTY vs SENSEX, Breakout vs Failed-Breakout, 1st vs 2nd FVG entry, monthly/daily tables, conflict & intrabar counters).
- `trades_<tag>.csv`: Trade-by-trade execution log with all 4 tracked stop/target levels, FVG metadata, charges, slippage, and P&L.
- `rejected_signals_<tag>.csv`: Every setup rejected by strategy or risk rules with exact reason.
- `daily_performance_<tag>.csv` and `monthly_performance_<tag>.csv`: Period breakdowns.
- `backtest_<tag>.log`: Detailed chronological simulation log.

---

## Current Limitations

- **Historical Option Chain Dependency**: Accurate INR options P&L requires historical 1-minute CE/PE option OHLC CSV data. Without it, the engine runs an honest `SIGNAL_ONLY_INDEX` simulation and never fabricates option premiums.
- **1-Minute Bar Resolution**: Intrabar price ordering inside a 1-minute bar is unknown from OHLC alone; the simulator uses a conservative stop-loss-first rule when both SL and target are touched in the same bar.
- **No Live Broker Connectivity**: Live order placement is intentionally unimplemented; only `IBrokerAdapter` and `SimulatedBrokerAdapter` exist.

---

## Future Broker Integration

Implement the `trading::IBrokerAdapter` interface in [include/BrokerInterface.h](include/BrokerInterface.h) for your authorized broker API (e.g., Zerodha Kite Connect, Dhan, Fyers, Upstox) and wire live 1m/15m candle feeds into `OrbFvgStrategy` and `RiskManager`. The core strategy state machines and risk engine require zero rewrites.

---

## Documentation Index

- [docs/STRATEGY_RULES.md](docs/STRATEGY_RULES.md) — Exact trading rules, state machines, and assumptions.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) — Module breakdown and data flow.
- [docs/DATA_FORMAT.md](docs/DATA_FORMAT.md) — CSV formats, timezone handling, and validation rules.
- [docs/BACKTESTING_GUIDE.md](docs/BACKTESTING_GUIDE.md) — Configuration tuning, target policies, and report interpretation.

## Backtest results (NIFTY 1-minute, Jan 2015 to Jan 2024)

Setup: 837,000+ one-minute bars, 2,240 trading days. Strategy: 15-minute opening-range breakout with a 1-minute Fair Value Gap entry.
All results are in index points, before brokerage, taxes and slippage (signal-only mode, no option prices).
Full tables are in the `results/` folder.
Test	Trades	Win rate	Net pts	Profit factor	Max drawdown	PF after 0.5 pt cost
Base (FVG-edge stop, previous-day high/low target)	4,943	20.6%	+3,689	1.21	519 pts	1.06
Fixed SL 10 / TP 10	11,343	50.8%	+1,779	1.03	814 pts	0.93
Fixed SL 10 / TP 12.5	10,787	45.7%	+2,963	1.05	780 pts	0.96
Fixed SL 10 / TP 15	10,342	41.7%	+4,116	1.07	755 pts	0.98
What I found
The base test has a profit factor of about 1.21 in both 2015-2019 (1.21) and 2020-2024 (1.22).
The edge is small: it falls to about 0.94 at a 1 pt cost per trade, and below 1.0 for all fixed-stop tests at 0.5 pt per trade.
Profit depends on a few large winners: the 20 largest winning trades in the base test add up to more than the total net profit.
2024 has only 19 trading days, so its numbers are not meaningful.
Limits: no option premiums, no brokerage or slippage in these runs, and results come from one instrument and one data source.
Reproduce the fixed-stop tests: apply `fixed_sl_tp.patch`, then set `fixed_index_sl_points` and `fixed_index_tp_points` under `stops_and_targets` in `config/strategy_config.json`.
