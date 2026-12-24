#pragma once

#include <memory>
#include <mutex>
#include <string>

#include "logos_module_context.h"

// Testimonial app for the registered Testimonial V2 program on the LEZ testnet.
// Every method returns a compact JSON object with "stage", "idlStatus" and, on
// refusal, "error". The app asks Field for a connection, lists the public
// accounts Field authorized, proposes text and username as the exact V2
// instruction, and attaches the program's registered IDL so Field can decode
// it. The user reviews it in Field; on official LEZ Core 0.8.1 it stays
// review-only. The app never signs, never sees a fee and never resends.
class Testimonial : public LogosModuleContext {
public:
    Testimonial();
    ~Testimonial();
    std::string name() const;
    std::string version() const;

    std::string connect();
    std::string refresh_connection();
    std::string load_accounts();
    std::string select_account(const std::string& account_id);
    std::string propose(const std::string& text, const std::string& username);
    std::string refresh_status();
    std::string state();

private:
    struct Impl;
    template<typename Step> std::string run(Step step);   // defined in the .cpp
    std::unique_ptr<Impl> impl_;
    std::mutex mutex_;
};
