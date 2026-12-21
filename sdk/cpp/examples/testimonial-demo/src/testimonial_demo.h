#pragma once

#include <memory>
#include <mutex>
#include <string>

#include "logos_module_context.h"

// Testimonial reference mini-app (sandbox, Testnet v1). Every method returns
// a compact JSON object with "stage" and, on refusal, "error". The app asks
// Field for a connection, lists the public accounts Field authorized, and
// proposes text and username; the user reviews, caps and approves it in
// Field. The app never signs, never sees a fee and never resends.
class TestimonialDemo : public LogosModuleContext {
public:
    TestimonialDemo();
    ~TestimonialDemo();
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
