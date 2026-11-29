#include <catch2/catch_test_macros.hpp>

#include <tartigrada/tartigrada.hpp>

using namespace tartigrada;

namespace {

// Critical section that records how often it is entered and whether it is
// currently held, so tests can check which queue operations it guards.
struct counting_cs_t
{
    static inline int entries = 0;
    static inline int depth   = 0;

    counting_cs_t()  noexcept { ++entries; ++depth; }
    ~counting_cs_t() noexcept { --depth; }

    static void reset() noexcept { entries = 0; depth = 0; }
};

struct ping_t : message_t<ping_t> {};
struct pong_t : message_t<pong_t> {};

// Message that is not ready until the test sets `ready`.
struct gated_t : message_t<gated_t>
{
    bool ready = false;
    bool is_ready() noexcept override { return ready; }
};

// On ping, sends pong and records CS activity around the send() call.
struct sender_t : actor_base_t
{
    pong_t pong;
    int    depth_in_handler = -1;
    int    entries_for_send = -1;

    explicit sender_t(environment_t& env)
        : actor_base_t{ env },
          pingHandler{ on<&sender_t::on_ping>() }
    {
        subscribe(&pingHandler);
    }

    void on_ping(ping_t*) noexcept
    {
        depth_in_handler = counting_cs_t::depth;
        const int before = counting_cs_t::entries;
        send(&pong);
        entries_for_send = counting_cs_t::entries - before;
    }

    handler_t pingHandler;
};

// Counts pings; re-posts the ping it is handling until it has seen `limit`.
struct echo_t : actor_base_t
{
    int pings = 0;
    int limit = 1;

    explicit echo_t(environment_t& env)
        : actor_base_t{ env },
          pingHandler{ on<&echo_t::on_ping>() }
    {
        subscribe(&pingHandler);
    }

    void on_ping(ping_t* ping) noexcept
    {
        if (++pings < limit) REQUIRE(send(ping));
    }

    handler_t pingHandler;
};

} // namespace

TEST_CASE("post() is guarded before the first dispatch()", "[environment]")
{
    counting_cs_t::reset();
    environment_t env{ critical_section<counting_cs_t> };
    ping_t ping;

    env.post(&ping);

    REQUIRE(counting_cs_t::entries == 1);
    REQUIRE(counting_cs_t::depth == 0);
}

TEST_CASE("dispatch() guards every message it checks", "[environment]")
{
    counting_cs_t::reset();
    environment_t env{ critical_section<counting_cs_t> };
    gated_t a, b;

    env.post(&a);
    env.post(&b);
    counting_cs_t::reset();

    // One CS for the queue length, then one per message checked.
    REQUIRE_FALSE(env.dispatch());
    REQUIRE(counting_cs_t::entries == 3);
    REQUIRE(counting_cs_t::depth == 0);

    b.ready = true;
    counting_cs_t::reset();
    REQUIRE(env.dispatch());
    REQUIRE(counting_cs_t::entries == 3);
    REQUIRE(counting_cs_t::depth == 0);
}

TEST_CASE("send() from a handler runs under the CS, handler body does not", "[environment]")
{
    counting_cs_t::reset();
    environment_t env{ critical_section<counting_cs_t> };
    sender_t      actor{ env };
    ping_t        ping;

    env.post(&ping);
    REQUIRE(env.dispatch());

    REQUIRE(actor.depth_in_handler == 0);
    REQUIRE(actor.entries_for_send == 1);
    REQUIRE(counting_cs_t::depth == 0);
}

TEST_CASE("default environment dispatches without a critical section", "[environment]")
{
    environment_t env;
    ping_t ping;

    env.post(&ping);
    REQUIRE(env.dispatch());
    REQUIRE_FALSE(env.dispatch());
}

TEST_CASE("posting a message that is already queued is ignored", "[environment]")
{
    environment_t env;
    echo_t        echo{ env };
    ping_t        ping;

    REQUIRE(env.post(&ping));
    REQUIRE_FALSE(env.post(&ping));

    REQUIRE(env.dispatch());
    REQUIRE_FALSE(env.dispatch());
    REQUIRE(echo.pings == 1);

    REQUIRE(env.post(&ping));      // delivered, so it can be posted again
    REQUIRE(env.dispatch());
    REQUIRE(echo.pings == 2);
}

TEST_CASE("a handler can post the message it is handling", "[environment]")
{
    environment_t env;
    echo_t        echo{ env };
    ping_t        ping;
    echo.limit = 3;

    env.post(&ping);
    while (env.dispatch()) {}

    REQUIRE(echo.pings == 3);
}

TEST_CASE("repeated post() is guarded by the CS", "[environment]")
{
    counting_cs_t::reset();
    environment_t env{ critical_section<counting_cs_t> };
    ping_t        ping;

    REQUIRE(env.post(&ping));
    REQUIRE_FALSE(env.post(&ping));
    REQUIRE(counting_cs_t::entries == 2);
    REQUIRE(counting_cs_t::depth == 0);
}
