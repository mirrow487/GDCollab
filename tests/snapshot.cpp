#include "../src/Snapshot.hpp"
#include <cassert>
int main() {
    Snapshot a{1,42,5,"Example","42,43","4","kS38,0,kA2,0;"};
    for (int i=0;i<10000;i++) a.level += "1,1,2,"+std::to_string(i)+",3,45;";
    auto bytes = a.pack();
    assert(bytes.size()>Snapshot::chunk);
    Download d;
    assert(!d.append(1,bytes.size(),"bad"));
    assert(!d.append(0,Snapshot::maxPacked+1,"bad"));
    while (!d.done()) {
        auto off=d.data.size();
        auto part=bytes.substr(off,Snapshot::chunk);
        assert(d.append(off,bytes.size(),part));
        assert(!d.append(off,bytes.size(),part));
    }
    Snapshot b;
    assert(b.unpack(d.data) && b.level==a.level && b.song==42 && b.length==5);
    d.data[3]^=1;
    assert(!b.unpack(d.data));
    a.level="kS38,0;garbage;";
    assert(!b.unpack(a.pack()));
    a.level="kS38,0;";
    assert(b.unpack(a.pack()));
}
