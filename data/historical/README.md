# Historical Market Data Directory

Place your real historical CSV files in this directory (`data/historical/`).
Update `config/nifty_config.json` and `config/sensex_config.json` to point to your files and set `"is_synthetic_data": false`.

See `docs/DATA_FORMAT.md` for exact CSV column schemas for:
- 1-minute index OHLC (`timestamp,open,high,low,close,volume`)
- 15-minute index OHLC (optional; auto-aggregated from 1m if omitted)
- Historical option chain OHLC (`timestamp,symbol,underlying,expiry,strike,option_type,open,high,low,close,volume,oi`)
