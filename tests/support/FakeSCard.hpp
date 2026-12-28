#pragma once

#include <functional>
#include <memory>
#include <vector>

#include "CardReader.hpp"

namespace beidtest {

class FakeSCardRegistry
{
public:
    static FakeSCardRegistry& instance();

    void reset();
    void setReaders(std::vector<std::shared_ptr<CardReader>> readers);
    void setListException(std::function<void()> thrower);
    void listReaders(std::vector<std::shared_ptr<CardReader>>& out);

private:
    std::vector<std::shared_ptr<CardReader>> readers_;
    std::function<void()> listException_;
};

} // namespace beidtest
