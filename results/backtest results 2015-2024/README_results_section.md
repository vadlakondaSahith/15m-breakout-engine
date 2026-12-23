## Backtest results (NIFTY 1-minute, Jan 2015 to Jan 2024)

**Setup:** 837,000+ one-minute bars, 2,240 trading days. Strategy: 15-minute opening-range breakout with a 1-minute Fair Value Gap entry.
All results are in **index points, before brokerage, taxes and slippage** (signal-only mode, no option prices).
Full tables are in the [`results/`](results/) folder.

|Test|Trades|Win rate|Net pts|Profit factor|Max drawdown|PF after 0.5 pt cost|
|-|-|-|-|-|-|-|
|Base (FVG-edge stop, previous-day high/low target)|4,943|20.6%|+3,689|1.21|519 pts|1.06|
|Fixed SL 10 / TP 10|11,343|50.8%|+1,779|1.03|814 pts|0.93|
|Fixed SL 10 / TP 12.5|10,787|45.7%|+2,963|1.05|780 pts|0.96|
|Fixed SL 10 / TP 15|10,342|41.7%|+4,116|1.07|755 pts|0.98|

**What I found**

* The base test has a profit factor of about 1.21 in both 2015-2019 (1.21) and 2020-2024 (1.22).
* The edge is small: it falls to about 0.94 at a 1 pt cost per trade, and below 1.0 for all fixed-stop tests at 0.5 pt per trade.
* Profit depends on a few large winners: the 20 largest winning trades in the base test add up to more than the total net profit.
* 2024 has only 19 trading days, so its numbers are not meaningful.

**Limits:** no option premiums, no brokerage or slippage in these runs, and results come from one instrument and one data source.

**Reproduce the fixed-stop tests:** apply `fixed\_sl\_tp.patch`, then set `fixed\_index\_sl\_points` and `fixed\_index\_tp\_points` under `stops\_and\_targets` in `config/strategy\_config.json`.

