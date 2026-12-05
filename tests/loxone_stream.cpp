#include "../firmware/loxone_stream.h"
#include <cassert>
#include <initializer_list>
#include <limits>

using namespace LoxoneWire;
int main() {
    Stream stream;
    ValueState state;
    double staged = 0;
    int records = 0;
    auto stage = [&](const uint8_t* bytes) {
        assert(bytes[0] == 0xf0);
        std::memcpy(&staged,bytes+16,sizeof(staged));
        ++records;
    };
    uint8_t header[8] = {3,2,0x80,0,0xff,0xff,0xff,0xff};
    assert(stream.feed(header,8,8,2,true,stage) == Result::More); // estimated, even if over limit
    header[2]=header[5]=header[6]=header[7]=0; header[4]=48;
    assert(stream.feed(header,3,8,2,true,stage) == Result::More);
    assert(stream.feed(header+3,5,8,2,true,stage) == Result::More);
    uint8_t values[48] = {0xf0};
    values[24]=0xf0;
    double value=55.25;
    std::memcpy(values+16,&value,8); std::memcpy(values+40,&value,8);
    // Two TCP reads within frame one, a continuation frame with the final bytes.
    assert(stream.feed(values,17,28,2,false,stage) == Result::More);
    assert(stream.feed(values+17,11,28,2,false,stage) == Result::More && records==1);
    assert(stream.feed(values+28,20,20,0,true,stage) == Result::Values && records==2);
    state.observe(staged);
    assert(state.input==55.25 && !state.pending); // first snapshot after auth
    state.observe(55.25); assert(!state.pending);
    state.observe(std::numeric_limits<double>::quiet_NaN()); assert(!state.pending);
    state.observe(54.5); assert(state.pending && state.input==54.5);
    state={}; state.observe(56); assert(!state.pending); // reconnect
    // Unlike a boiler command, the display follows the level in the first table.
    for (double initial : {0.0,1.0}) {
        ValueState gate;
        auto receive = [&](double v) { if (binaryLevel(v)) gate.observe(v,true); };
        receive(0.5); assert(!gate.seen && !gate.pending);
        receive(initial); assert(gate.pending && gate.input==initial);
        receive(-1); receive(std::numeric_limits<double>::quiet_NaN());
        assert(gate.pending && gate.input==initial);
        gate.pending=false;
        receive(initial); assert(!gate.pending);
        receive(1-initial); assert(gate.pending && gate.input==1-initial);
    }

    header[1]=0; header[4]=2;
    const uint8_t json[]={'{','}'};
    assert(stream.feed(header,8,8,2,true,stage)==Result::More);
    assert(stream.feed(json,2,2,1,true,stage)==Result::Reply);
    assert(std::strcmp(stream.reply(),"{}")==0);
    header[1]=6; header[4]=0;
    assert(stream.feed(header,8,8,2,true,stage)==Result::More);
    header[1]=2; header[4]=25;
    assert(stream.feed(header,8,8,2,true,stage)==Result::Error); // partial numeric stride
    Stream bad; header[4]=48;
    assert(bad.feed(header,8,8,2,true,stage)==Result::More);
    assert(bad.feed(values,24,24,2,true,stage)==Result::Error); // truncated table cannot commit
    Stream wrongOpcode;
    assert(wrongOpcode.feed(header,8,8,0,true,stage)==Result::Error);
    Stream oversized; header[1]=0; header[4]=0; header[5]=16;
    assert(oversized.feed(header,8,8,2,true,stage)==Result::Error);
}
