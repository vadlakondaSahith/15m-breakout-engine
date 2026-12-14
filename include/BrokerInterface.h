#ifndef TRADING_BROKER_INTERFACE_H
#define TRADING_BROKER_INTERFACE_H

#include "Candle.h"
#include "Instrument.h"
#include <cstdint>
#include <string>

namespace trading {

struct BrokerOrderRequest {
    std::string instrument_symbol;
    std::string exchange;
    OptionType option_type = OptionType::NONE;
    std::string option_symbol;
    bool is_buy = true;
    int quantity = 0; // lots * lot_size
    double limit_price = 0.0;
    double trigger_sl = 0.0;
    double target_price = 0.0;
    std::string tag;
};

struct BrokerOrderResponse {
    bool accepted = false;
    std::string order_id;
    double fill_price = 0.0;
    int64_t fill_timestamp = 0;
    std::string status_message;
};

// Abstract broker adapter interface so future live/paper brokers (e.g., Zerodha Kite,
// Dhan, Fyers, Upstox) can plug in without altering the strategy engine.
class IBrokerAdapter {
public:
    virtual ~IBrokerAdapter() {}
    virtual std::string name() const = 0;
    virtual bool isConnected() const = 0;
    virtual bool isPaperOnly() const = 0;
    virtual BrokerOrderResponse placeOrder(const BrokerOrderRequest& request) = 0;
    virtual bool cancelOrder(const std::string& order_id) = 0;
    virtual double getLastOptionLtp(const std::string& option_symbol) const = 0;
};

// Safe default simulation adapter: never sends real-money orders.
class SimulatedBrokerAdapter : public IBrokerAdapter {
public:
    std::string name() const override { return "SimulatedPaperBroker"; }
    bool isConnected() const override { return true; }
    bool isPaperOnly() const override { return true; }

    BrokerOrderResponse placeOrder(const BrokerOrderRequest& request) override {
        BrokerOrderResponse resp;
        resp.accepted = true;
        resp.order_id = "SIM-" + request.tag;
        resp.fill_price = request.limit_price;
        resp.status_message = "Simulated paper fill (no live broker connection)";
        return resp;
    }

    bool cancelOrder(const std::string& /*order_id*/) override { return true; }
    double getLastOptionLtp(const std::string& /*option_symbol*/) const override { return 0.0; }
};

} // namespace trading

#endif // TRADING_BROKER_INTERFACE_H
