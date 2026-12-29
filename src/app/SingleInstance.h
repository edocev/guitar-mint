#pragma once

#include <string>

namespace rig::app
{
/// Makes sure the program runs once per user, as two would fight over the card. Starting it again asks the first one
/// to show itself. The kernel forgets the name when the program ends, also after a crash.
class SingleInstance
{
public:
    explicit SingleInstance(const std::string& name);
    ~SingleInstance();
    SingleInstance(const SingleInstance&) = delete;
    SingleInstance& operator=(const SingleInstance&) = delete;
    SingleInstance(SingleInstance&&) = delete;
    SingleInstance& operator=(SingleInstance&&) = delete;

    [[nodiscard]] bool first() const noexcept { return first_; }
    void askToShow() const noexcept;           // from the second one
    [[nodiscard]] bool asked() const noexcept; // in the first one, now and then

private:
    std::string address_;
    int socket_ = -1;
    bool first_ = true; // also if sockets do not work at all: better twice than never
};
} // namespace rig::app
