#include "../src/Peer.hpp"
#include <cassert>
int main() {
    Peer a,b;
    a.host=true;
    a.room=b.room=3456;
    a.owner=b.owner=b.partner=12;
    a.local="1234567890abcdef";
    b.local="fedcba0987654321";
    a.layout=b.layout="same";
    a.receive(34,b.hello()+"wrong");
    assert(!a.partner);
    a.receive(34,b.hello());
    assert(a.partner==34 && !a.joined);
    auto accept=a.accept();
    b.receive(42,accept);
    assert(!b.joined);
    b.receive(12,accept);
    assert(b.joined);
    auto edit=a.update("1 2 0\nID 1","\nb_0 -",{"b_0"});
    b.receive(99,edit);
    assert(b.inbox.empty());
    b.receive(12,edit);
    assert(b.inbox.size()==1 && !b.conflict("b_0"));
    auto simultaneous=b.update("1 2 0\nID 2","\nb_1 -",{"b_1"});
    a.receive(34,simultaneous);
    assert(a.conflict("b_0") && !a.conflict("b_1"));
    b.finish(true);
    a.finish(true);
    a.receive(34,b.update("1 2 0\nID 2","",{}));
    assert(!a.conflict("b_0"));
    a.finish(false);
    assert(a.outstanding.empty());
    assert(b.update("1 2 0\nID 2","",{}).empty());
    b.receive(12,edit);
    assert(!b.error.empty());
}
