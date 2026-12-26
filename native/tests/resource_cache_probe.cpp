#include "link/remote.hpp"
#include "link/core.hpp"
#include <algorithm>
#include <chrono>
#include <iomanip>
#include <iostream>
#include <memory>
#include <sstream>
#include <string>
using namespace linkworld;
namespace {
Value evidence(const std::string* body=nullptr){
  const auto s=remoteResourceCacheStats();
  Value::Map value{{"okay",true},{"bytes",double(s.bytes)},{"maxBytes",double(s.maxBytes)},{"entries",double(s.entries)},{"peakOwnedBytes",double(s.peakOwnedBytes)},
    {"hits",double(s.hits)},{"misses",double(s.misses)},{"networkBodyBytes",double(s.networkBodyBytes)},{"avoidedBodyBytes",double(s.avoidedBodyBytes)},{"legacyFallbacks",double(s.legacyFallbacks)}};
  if(body){std::ostringstream hex;for(std::size_t i=0;i<std::min<std::size_t>(32,body->size());++i)hex<<std::hex<<std::setfill('0')<<std::setw(2)<<unsigned(static_cast<unsigned char>((*body)[i]));value.emplace("size",double(body->size()));value.emplace("prefix",hex.str());}
  return value;
}
}
int main(){
  std::unique_ptr<RemoteSession> session;
  configureRemoteResourceCache(true);
  for(std::string line;std::getline(std::cin,line);){
    try{
      std::istringstream input(line);std::string operation,address,path;std::size_t cap=0;input>>operation;
      if(operation=="CONFIG"){int enabled=0;input>>enabled>>cap;configureRemoteResourceCache(enabled!=0,cap);}
      else if(operation=="CLEAR")clearRemoteResourceCache();
      else if(operation=="OPEN"){input>>address;session=std::make_unique<RemoteSession>(parseRemoteLink(address));}
      else if(operation=="CLOSE")session.reset();
      else if(operation=="FETCH"||operation=="CANCEL"){
        input>>address>>std::quoted(path)>>cap;
        std::stop_source stop;if(operation=="CANCEL")stop.request_stop();
        RemoteSession temporary(parseRemoteLink(address));const auto body=temporary.fetch(path,cap,stop.get_token());
        std::cout<<evidence(&body).display()<<std::endl;continue;
      }else if(operation=="GET"){
        input>>std::quoted(path)>>cap;if(!session)throw std::runtime_error("No open test session");
        const auto body=session->fetch(path,cap);std::cout<<evidence(&body).display()<<std::endl;continue;
      }else if(operation!="STATS")throw std::runtime_error("Unknown cache probe command");
      std::cout<<evidence().display()<<std::endl;
    }catch(const std::exception& error){std::cout<<Value(Value::Map{{"okay",false},{"error",error.what()}}).display()<<std::endl;}
  }
  session.reset();configureRemoteResourceCache(false);return 0;
}
