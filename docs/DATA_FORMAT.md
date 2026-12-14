# Market Data CSV Format & Hygiene Rules

## 1. Index OHLC CSV (`1-minute` and optional `15-minute`)

### Required Columns (case-insensitive header)
- `timestamp` (or `datetime` / `date_time`, or separate `date` and `time` columns)
- `open`, `high`, `low`, `close`
- `volume` (optional; defaults to `0.0` if omitted)

### Example
```csv
# SYNTHETIC SAMPLE DATA - NOT REAL MARKET DATA
timestamp,open,high,low,close,volume
2025-01-14 09:15:00,23560.00,23572.00,23548.00,23565.00,15000
2025-01-14 09:16:00,23565.00,23570.00,23558.00,23562.00,14200
```

### Supported Timestamp Formats
- `YYYY-MM-DD HH:MM:SS` or `YYYY-MM-DD HH:MM` (interpreted in `input_tz_offset_minutes`, default `+330` = IST)
- `YYYY-MM-DDTHH:MM:SSZ` (UTC automatically converted to IST `+05:30`)
- `YYYY-MM-DDTHH:MM:SS+HH:MM` (converted to IST)

### Timestamp Convention
- Default (`"timestamp_convention": "BAR_OPEN"`): `09:15:00` on a 1m bar represents `[09:15:00, 09:16:00)`, and `09:15:00` on a 15m bar represents `[09:15:00, 09:30:00)`.
- If your vendor timestamps bars at close (`09:16:00` for the first 1m bar), set `"timestamp_convention": "BAR_CLOSE"`.

---

## 2. Historical Option Chain CSV

### Required Columns
`timestamp,symbol,underlying,expiry,strike,option_type,open,high,low,close,volume,oi`

### Example
```csv
timestamp,symbol,underlying,expiry,strike,option_type,open,high,low,close,volume,oi
2025-01-14 09:49:00,NIFTY_2025-01-16_23600_CE,NIFTY,2025-01-16,23600,CE,119.00,122.00,118.00,120.00,1500,50000
```

- `expiry` must use `YYYY-MM-DD`.
- `option_type` must be `CE` or `PE`.
- When this file is unavailable or does not cover a signal timestamp, the engine falls back to `SIGNAL_ONLY_INDEX` mode and **never fabricates option candles**.

---

## 3. Data Validation & Cleaning
- Rows with invalid prices (`<= 0`, `NaN`, `high < low`, `high < open/close`, `low > open/close`) are skipped and counted in `DataLoadReport::invalid_rows`.
- All candles are chronologically sorted.
- Duplicate timestamps are detected and resolved via `duplicate_timestamp_policy` (`KEEP_FIRST` or `KEEP_LAST`).
- Missing bars inside `[session_start, session_end)` are reported in `DataLoadReport::missing_gaps`.
