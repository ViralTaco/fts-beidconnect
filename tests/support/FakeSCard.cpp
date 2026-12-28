#include "FakeSCard.hpp"
#include "SCard.hpp"

namespace beidtest {

FakeSCardRegistry& FakeSCardRegistry::instance()
{
    static FakeSCardRegistry registry;
    return registry;
}

void FakeSCardRegistry::reset()
{
    readers_.clear();
    listException_ = nullptr;
}

void FakeSCardRegistry::setReaders(std::vector<std::shared_ptr<CardReader>> readers)
{
    readers_ = std::move(readers);
    listException_ = nullptr;
}

void FakeSCardRegistry::setListException(std::function<void()> thrower)
{
    listException_ = std::move(thrower);
}

void FakeSCardRegistry::listReaders(std::vector<std::shared_ptr<CardReader>>& out)
{
    if (listException_) {
        listException_();
    }
    for (const auto& reader : readers_) {
        out.push_back(reader);
    }
}

} // namespace beidtest

// Test double implementation of SCard for deterministic RequestHandler tests
SCard::SCard()
{
    hCard = 0;
}

void SCard::beginTransaction()
{
}

void SCard::endTransaction()
{
}

void SCard::listReaders(std::vector<std::shared_ptr<CardReader>>& readers)
{
    beidtest::FakeSCardRegistry::instance().listReaders(readers);
}

long SCard::connect()
{
    return 0;
}

void SCard::disconnect()
{
}

bool SCard::isPinPad()
{
    return false;
}

CardAPDUResponse SCard::apdu(const CardAPDU& /*apdu*/)
{
    throw NotImplementedException("FakeSCard::apdu");
}

void SCard::verify_pinpad(unsigned char /*format*/,
                          unsigned char /*PINBlock*/,
                          size_t /*PINLength*/,
                          uint16_t /*PINMaxExtraDigit*/,
                          const unsigned char /*pinAPDU*/[],
                          size_t /*l_pinAPDU*/,
                          uint16_t* /*sw*/)
{
    throw NotImplementedException("FakeSCard::verify_pinpad");
}
