#include "Request.hpp"
#include <boost/property_tree/ptree.hpp>
#include <boost/property_tree/json_parser.hpp>
#include "util.h"

std::string Request::valueForKey(std::string key)
{
    if (!ssRequest)
    {
        return "";
    }
    std::stringstream ss(ssRequest->str());
    boost::property_tree::ptree pt;
    boost::property_tree::read_json(ss, pt);
    return pt.get<std::string>(key, "");
}
