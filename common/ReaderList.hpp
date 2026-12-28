#pragma once

#ifndef ReaderList_hpp
#define ReaderList_hpp

#include "CardReader.hpp"
#include <iostream>
#include <vector>
#include <memory>

#include <stdio.h>

class ReaderList
{
public:
   ReaderList(){ listReaders(); };
   virtual ~ReaderList();
   std::shared_ptr<CardReader> getReaderByName(std::string readername);
   std::shared_ptr<CardReader> getReaderByIndex(unsigned int index);
   std::shared_ptr<CardReader> getFirstReaderWithSupportedCardType(int type[], int size);
   std::vector<std::shared_ptr<CardReader>> readers;
private:
   void listReaders();
   std::shared_ptr<CardReader> returnFirstReaderWithSupportedCardType(int type[], int size);
};

#endif /* ReaderList_hpp */
