#pragma once

#include "handler.hpp"
#include "platform.hpp"
#include "queue.hpp"

namespace tartigrada
{

struct actor_base_t;


class environment_t
{
public:
  // Queue accesses are not guarded. Use this on hosts without interrupts.
  constexpr environment_t() noexcept
      : environment_t{ critical_section<empty_critical_section_t> } {}

  // Every queue access runs under CS, a RAII type that disables interrupts
  // in its constructor and restores them in its destructor. ISRs and
  // handlers may then call post() while dispatch() runs:
  //
  //   environment_t env{ critical_section<avr_cs_t> };
  template<class CS>
  constexpr explicit environment_t(critical_section_tag_t<CS>) noexcept
      : push_{ &locked_push<CS> }, take_ready_{ &locked_take_ready<CS> } {}

  // Queues msg. A message that is already queued is left where it is and
  // post() returns false: it will be delivered once, with its fields as they
  // are at delivery time. A handler may post the message it is handling,
  // because dispatch() removes it from the queue before calling handlers.
  // A message must not be queued in two environments at once.
  bool post(message_base_t* msg) noexcept
  {
    return push_(messageQueue, msg);
  }

  void subscribe(handler_ptr* h) noexcept
  {
    handles.push_back(h);
  }

  // Delivers one ready message to all handlers. Returns false if no queued
  // message is ready. Handlers run outside the critical section.
  [[nodiscard]] bool dispatch() noexcept
  {
    auto* const msg = take_ready_(messageQueue);
    if (!msg) return false;

    const auto  id   = msg->get_id();
    auto* const addr = msg->get_address();
    for (auto* h : handles)
      h->call(msg, id, addr);
    return true;
  }

  [[nodiscard]] constexpr actor_base_t* supervisor() const noexcept { return supervisor_; }
  constexpr void set_supervisor(actor_base_t* s)          noexcept { supervisor_ = s; }

private:
  using message_queue_t = queue<message_base_t>;
  using push_fn_t       = bool (*)(message_queue_t&, message_base_t*) noexcept;
  using take_ready_fn_t = message_base_t* (*)(message_queue_t&) noexcept;

  template<class CS>
  static bool locked_push(message_queue_t& q, message_base_t* msg) noexcept
  {
    [[maybe_unused]] CS cs;
    if (q.contains(msg)) return false;
    q.push_back(msg);
    return true;
  }

  // Pops the first ready message and moves not-ready ones to the back.
  // Checks only the messages queued at the start, so a queue with no ready
  // message returns nullptr instead of spinning. Each check takes its own
  // critical section, so interrupts can run between checks.
  template<class CS>
  static message_base_t* locked_take_ready(message_queue_t& q) noexcept
  {
    tartigrada::size_t pending;
    {
      [[maybe_unused]] CS cs;
      pending = q.length();
    }
    for (; pending > 0; --pending)
    {
      [[maybe_unused]] CS cs;
      auto* const msg = q.front();
      q.pop_front();
      if (msg->is_ready()) return msg;
      q.push_back(msg);
    }
    return nullptr;
  }

  message_queue_t    messageQueue;
  queue<handler_ptr> handles;
  actor_base_t*      supervisor_ = nullptr;
  push_fn_t          push_;
  take_ready_fn_t    take_ready_;
};

} // namespace tartigrada
