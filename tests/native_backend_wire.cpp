#include "Society/Native/NativeBackendWire.h"
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <string>
#include <vector>
using ii::core::Value;
using society::native::BackendFrames;
static void check(bool value,const char *message) { if(!value){std::cerr<<message<<'\n';std::exit(1);} }
int main() {
    auto first=BackendFrames::encode(Value(Value::Object{{"type",Value("state")},{"n",Value(2)}}));
    auto second=BackendFrames::encode(Value(Value::Object{{"type",Value("result")}}));
    check(bool(first)&&bool(second),"encode objects");
    BackendFrames frames; std::vector<Value> output;
    for(char c:*first) check(frames.feed(std::string_view(&c,1),output),"fragmented frame");
    check(output.size()==1,"one frame after fragments");
    const auto combined=*second+*first;
    check(frames.feed(combined,output)&&output.size()==3,"multiple frames in one read");
    std::string oversized("\x00\x10\x00\x01",4);
    check(!frames.feed(oversized,output),"oversized frame rejected");
    check(!frames.feed(*first,output),"failed stream stays failed");
    frames.reset();
    check(frames.feed(*second,output),"reset allows a new connection");
    frames.reset(); std::string invalid("\0\0\0\x03",4); invalid += "bad";
    check(!frames.feed(invalid,output),"invalid JSON rejected");
    check(!BackendFrames::encode(Value("non-object")),"non-object rejected");
    const Value nested(Value::Object{{"items",Value(Value::Array{
        Value(-42),Value(std::numeric_limits<std::uint64_t>::max()),Value("한글"),
        Value(Value::Object{{"empty",Value()},{"ok",Value(true)}})})}});
    const auto nestedFrame=BackendFrames::encode(nested);
    frames.reset(); std::vector<Value> nestedOutput;
    check(nestedFrame&&frames.feed(*nestedFrame,nestedOutput)&&nestedOutput.size()==1&&nestedOutput.front()==nested,
        "nested values and large integers survive the JSON boundary");
    {
    const Value nested(Value::Object{{"label",Value("한글")},{"items",Value(Value::Array{
        Value(std::numeric_limits<std::uint64_t>::max()),Value(true),Value()})}});
    const auto roundtrip=BackendFrames::encode(nested); check(bool(roundtrip),"encode nested Core value");
    frames.reset(); output.clear();
    check(frames.feed(*roundtrip,output) && output.size()==1 && output.front()==nested,
          "nested UTF-8 and unsigned integer survive the JSON boundary");
    }
}
