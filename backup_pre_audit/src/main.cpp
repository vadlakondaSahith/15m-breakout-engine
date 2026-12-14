#include "Analytics.h"
#include "Backtester.h"
#include "Config.h"
#include "Logger.h"
#include "MarketData.h"
#include "TimeUtils.h"

#include <cstdlib>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>

using namespace trading;

namespace {

struct CliOptions {
    std::string strategy_cfg_path = "config/strategy_config.json";
    std::string nifty_cfg_path = "config/nifty_config.json";
    std::string sensex_cfg_path = "config/sensex_config.json";
    std::string export_tag = "latest";
};

void printBanner() {
    std::cout << "====================================================================\n";
    std::cout << "  NIFTY 50 & SENSEX 15m ORB + 1m FVG ALGORITHMIC TRADING SYSTEM\n";
    std::cout << "  Mode: Research & Historical Simulation (No Live Order Execution)\n";
    std::cout << "====================================================================\n";
}

void printHelp() {
    printBanner();
    std::cout << "\nUsage:\n"
              << "  trading_system                       Launch interactive menu\n"
              << "  trading_system --instruments         Display configured instruments\n"
              << "  trading_system --validate            Validate strategy & instrument configs\n"
              << "  trading_system --load-data <TARGET>  Load & audit CSV data (NIFTY|SENSEX|ALL)\n"
              << "  trading_system --backtest <TARGET>   Run backtest & export reports (NIFTY|SENSEX|ALL)\n"
              << "  trading_system --run-tests           Execute automated test suite\n"
              << "\nOptional Flags:\n"
              << "  --strategy-config <path>   Default: config/strategy_config.json\n"
              << "  --nifty-config <path>      Default: config/nifty_config.json\n"
              << "  --sensex-config <path>     Default: config/sensex_config.json\n"
              << "  --export-tag <tag>         Default: latest\n";
}

bool loadAllConfigs(const CliOptions& opts,
                    StrategyConfig& s_cfg,
                    InstrumentConfig& nifty_cfg,
                    InstrumentConfig& sensex_cfg) {
    std::string err;
    if (!ConfigLoader::loadStrategyConfig(opts.strategy_cfg_path, s_cfg, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return false;
    }
    if (!ConfigLoader::loadInstrumentConfig(opts.nifty_cfg_path, nifty_cfg, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return false;
    }
    if (!ConfigLoader::loadInstrumentConfig(opts.sensex_cfg_path, sensex_cfg, err)) {
        std::cerr << "[ERROR] " << err << "\n";
        return false;
    }
    return true;
}

void displayInstruments(const InstrumentConfig& nifty, const InstrumentConfig& sensex) {
    std::cout << "\n--- Configured Instruments ---\n";
    const InstrumentConfig* list[2] = {&nifty, &sensex};
    for (int i = 0; i < 2; ++i) {
        const InstrumentConfig& ic = *list[i];
        std::cout << "  " << (i + 1) << ". " << ic.display_name << " (" << ic.symbol << ")\n"
                  << "     Exchange: " << ic.exchange
                  << " | Lot Size: " << ic.lot_size
                  << " | Strike Step: " << ic.strike_step << "\n"
                  << "     Strike Selection: " << ConfigLoader::strikeSelectionToString(ic.strike_selection)
                  << " | Expiry: " << ConfigLoader::expiryPrefToString(ic.expiry_preference) << "\n"
                  << "     1m CSV: " << ic.data_1m_path << "\n"
                  << "     15m CSV: " << (ic.data_15m_path.empty() ? "(auto-aggregated from 1m)" : ic.data_15m_path) << "\n"
                  << "     Options CSV: " << (ic.options_data_path.empty() ? "(none - signal-only mode)" : ic.options_data_path) << "\n"
                  << "     Synthetic Flag: " << (ic.is_synthetic_data ? "YES (Sample/Synthetic)" : "NO") << "\n";
    }
}

bool validateConfigsCommand(const StrategyConfig& s_cfg,
                            const InstrumentConfig& nifty,
                            const InstrumentConfig& sensex) {
    std::cout << "\n--- Validating Configurations ---\n";
    bool all_ok = true;
    const InstrumentConfig* list[2] = {&nifty, &sensex};
    for (int i = 0; i < 2; ++i) {
        ValidationResult res = ConfigLoader::validate(s_cfg, list[i]);
        std::cout << "  [" << list[i]->symbol << "] Valid: " << (res.valid ? "PASS" : "FAIL") << "\n";
        for (size_t e = 0; e < res.errors.size(); ++e) {
            std::cout << "    ERROR: " << res.errors[e] << "\n";
        }
        for (size_t w = 0; w < res.warnings.size(); ++w) {
            std::cout << "    WARN:  " << res.warnings[w] << "\n";
        }
        if (!res.valid) all_ok = false;
    }
    return all_ok;
}

void printDataReport(const std::string& label, const DataLoadReport& rep) {
    if (rep.file_path.empty()) return;
    std::cout << "    [" << label << "] File: " << rep.file_path << "\n"
              << "      Rows Read: " << rep.total_rows
              << " | Valid: " << rep.valid_candles
              << " | Invalid Skipped: " << rep.invalid_rows
              << " | Duplicates: " << rep.duplicate_timestamps
              << " | Missing Session Bars: " << rep.missing_candles_count
              << " | Synthetic: " << (rep.marked_synthetic ? "YES" : "NO") << "\n";
}

bool loadDataForTarget(const std::string& target,
                       const StrategyConfig& s_cfg,
                       const InstrumentConfig& nifty,
                       const InstrumentConfig& sensex,
                       std::vector<MarketDataSet>& out_datasets) {
    out_datasets.clear();
    std::vector<const InstrumentConfig*> targets;
    if (target == "NIFTY") targets.push_back(&nifty);
    else if (target == "SENSEX") targets.push_back(&sensex);
    else targets = {&nifty, &sensex};

    for (size_t i = 0; i < targets.size(); ++i) {
        MarketDataSet ds;
        std::string err;
        std::cout << "\nLoading market data for " << targets[i]->symbol << "...\n";
        if (!MarketDataLoader::loadInstrumentData(*targets[i], s_cfg, ds, err)) {
            std::cerr << "[ERROR] Failed loading " << targets[i]->symbol << ": " << err << "\n";
            return false;
        }
        printDataReport("1m Index", ds.report_1m);
        printDataReport("15m Index", ds.report_15m);
        if (!ds.instrument.options_data_path.empty()) {
            printDataReport("Options OHLC", ds.report_options);
        }
        std::cout << "    Mode: "
                  << (ds.has_options_data ? "OPTIONS_PREMIUM (Historical Option Chain Available)"
                                          : "SIGNAL_ONLY_INDEX (No Historical Option Chain)")
                  << "\n";
        out_datasets.push_back(ds);
    }
    return true;
}

bool runBacktestCommand(const std::string& target,
                        const CliOptions& opts,
                        const StrategyConfig& s_cfg,
                        const InstrumentConfig& nifty,
                        const InstrumentConfig& sensex,
                        std::vector<BacktestResult>& out_results,
                        FullAnalyticsReport& out_report) {
    std::vector<MarketDataSet> datasets;
    if (!loadDataForTarget(target, s_cfg, nifty, sensex, datasets)) {
        return false;
    }

    Logger logger;
    TimeUtils::ensureDirectory(s_cfg.reports_dir);
    logger.setLogFile(s_cfg.reports_dir + "/backtest_" + opts.export_tag + ".log");
    logger.setMinLevel(LogLevel::INFO);
    logger.setConsoleEnabled(false);

    Backtester engine(s_cfg, &logger);
    out_results.clear();
    for (size_t i = 0; i < datasets.size(); ++i) {
        out_results.push_back(engine.run(datasets[i]));
    }

    out_report = AnalyticsEngine::analyze(out_results);
    std::cout << "\n" << AnalyticsEngine::formatSummaryText(out_report, out_results) << "\n";

    std::string exp_err;
    if (AnalyticsEngine::exportReports(s_cfg.reports_dir, opts.export_tag, out_report, out_results, exp_err)) {
        std::cout << "Reports exported to '" << s_cfg.reports_dir << "/':\n"
                  << "  - summary_" << opts.export_tag << ".txt\n"
                  << "  - trades_" << opts.export_tag << ".csv\n"
                  << "  - rejected_signals_" << opts.export_tag << ".csv\n"
                  << "  - daily_performance_" << opts.export_tag << ".csv\n"
                  << "  - monthly_performance_" << opts.export_tag << ".csv\n"
                  << "  - backtest_" << opts.export_tag << ".log\n";
    } else {
        std::cerr << "[ERROR] " << exp_err << "\n";
        return false;
    }
    return true;
}

int runAutomatedTestsCommand(const char* argv0) {
    std::string exe_path = argv0 ? std::string(argv0) : "";
    size_t slash = exe_path.find_last_of("/\\");
    std::string dir = (slash != std::string::npos) ? exe_path.substr(0, slash + 1) : "";
#ifdef _WIN32
    std::string test_cmd = "\"" + dir + "trading_tests.exe\"";
#else
    std::string test_cmd = "\"" + dir + "trading_tests\"";
#endif
    std::cout << "\nRunning automated tests via: " << test_cmd << "\n";
    int rc = std::system(test_cmd.c_str());
    return rc == 0 ? 0 : 1;
}

void runInteractiveMenu(const CliOptions& opts, const char* argv0) {
    printBanner();

    StrategyConfig s_cfg;
    InstrumentConfig nifty_cfg, sensex_cfg;
    if (!loadAllConfigs(opts, s_cfg, nifty_cfg, sensex_cfg)) {
        return;
    }

    bool has_last_backtest = false;
    std::vector<BacktestResult> last_results;
    FullAnalyticsReport last_report;

    while (true) {
        std::cout << "\n--- Main Menu ---\n"
                  << "  1. Display available instruments\n"
                  << "  2. Validate configuration files\n"
                  << "  3. Load & audit market data (NIFTY & SENSEX)\n"
                  << "  4. Run NIFTY 50 backtest\n"
                  << "  5. Run SENSEX backtest\n"
                  << "  6. Run BOTH NIFTY 50 & SENSEX backtests\n"
                  << "  7. Re-export last analytics & trade logs\n"
                  << "  8. Run automated test suite\n"
                  << "  9. Exit\n"
                  << "Select option [1-9]: ";

        std::string choice;
        if (!std::getline(std::cin, choice)) break;
        choice = TimeUtils::trim(choice);

        if (choice == "1") {
            displayInstruments(nifty_cfg, sensex_cfg);
        } else if (choice == "2") {
            validateConfigsCommand(s_cfg, nifty_cfg, sensex_cfg);
        } else if (choice == "3") {
            std::vector<MarketDataSet> ds;
            loadDataForTarget("ALL", s_cfg, nifty_cfg, sensex_cfg, ds);
        } else if (choice == "4") {
            CliOptions run_opts = opts;
            run_opts.export_tag = "nifty";
            has_last_backtest = runBacktestCommand("NIFTY", run_opts, s_cfg, nifty_cfg, sensex_cfg, last_results, last_report);
        } else if (choice == "5") {
            CliOptions run_opts = opts;
            run_opts.export_tag = "sensex";
            has_last_backtest = runBacktestCommand("SENSEX", run_opts, s_cfg, nifty_cfg, sensex_cfg, last_results, last_report);
        } else if (choice == "6") {
            CliOptions run_opts = opts;
            run_opts.export_tag = "combined";
            has_last_backtest = runBacktestCommand("ALL", run_opts, s_cfg, nifty_cfg, sensex_cfg, last_results, last_report);
        } else if (choice == "7") {
            if (!has_last_backtest) {
                std::cout << "No backtest has been run in this session yet. Run option 4, 5, or 6 first.\n";
            } else {
                std::string err;
                if (AnalyticsEngine::exportReports(s_cfg.reports_dir, opts.export_tag, last_report, last_results, err)) {
                    std::cout << "Re-exported reports to " << s_cfg.reports_dir << " with tag '" << opts.export_tag << "'.\n";
                } else {
                    std::cerr << "[ERROR] " << err << "\n";
                }
            }
        } else if (choice == "8") {
            runAutomatedTestsCommand(argv0);
        } else if (choice == "9" || choice == "q" || choice == "quit") {
            std::cout << "Exiting.\n";
            break;
        } else {
            std::cout << "Invalid choice. Enter 1-9.\n";
        }
    }
}

} // namespace

int main(int argc, char* argv[]) {
    CliOptions opts;
    std::string action;
    std::string target = "ALL";

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--help" || arg == "-h") {
            printHelp();
            return 0;
        } else if (arg == "--strategy-config" && i + 1 < argc) {
            opts.strategy_cfg_path = argv[++i];
        } else if (arg == "--nifty-config" && i + 1 < argc) {
            opts.nifty_cfg_path = argv[++i];
        } else if (arg == "--sensex-config" && i + 1 < argc) {
            opts.sensex_cfg_path = argv[++i];
        } else if (arg == "--export-tag" && i + 1 < argc) {
            opts.export_tag = argv[++i];
        } else if (arg == "--instruments") {
            action = "instruments";
        } else if (arg == "--validate") {
            action = "validate";
        } else if (arg == "--load-data") {
            action = "load-data";
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                target = argv[++i];
            }
        } else if (arg == "--backtest") {
            action = "backtest";
            if (i + 1 < argc && argv[i + 1][0] != '-') {
                target = argv[++i];
            }
        } else if (arg == "--run-tests") {
            action = "run-tests";
        } else {
            std::cerr << "Unknown or incomplete argument: " << arg << "\n";
            printHelp();
            return 1;
        }
    }

    if (action.empty()) {
        runInteractiveMenu(opts, argv[0]);
        return 0;
    }

    if (action == "run-tests") {
        return runAutomatedTestsCommand(argv[0]);
    }

    StrategyConfig s_cfg;
    InstrumentConfig nifty_cfg, sensex_cfg;
    if (!loadAllConfigs(opts, s_cfg, nifty_cfg, sensex_cfg)) {
        return 1;
    }

    if (action == "instruments") {
        displayInstruments(nifty_cfg, sensex_cfg);
        return 0;
    }

    if (action == "validate") {
        return validateConfigsCommand(s_cfg, nifty_cfg, sensex_cfg) ? 0 : 1;
    }

    if (action == "load-data") {
        std::vector<MarketDataSet> ds;
        return loadDataForTarget(target, s_cfg, nifty_cfg, sensex_cfg, ds) ? 0 : 1;
    }

    if (action == "backtest") {
        std::vector<BacktestResult> results;
        FullAnalyticsReport report;
        return runBacktestCommand(target, opts, s_cfg, nifty_cfg, sensex_cfg, results, report) ? 0 : 1;
    }

    return 0;
}
