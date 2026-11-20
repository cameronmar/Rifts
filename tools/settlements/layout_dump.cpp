// Prints every placed settlement piece of a story zone, one per line:
//   piece <name> <x> <z> <yaw> <scale> <goneAfter|->
// plus the zone's spots and fires, for plan.py to draw. Built with the NDK
// and run on the phone (plan.sh), or on the PC with Visual Studio (tools/tests/host.sh shows how).
#include <cstdio>
#include <cstdlib>
#include "Settlement.h"

int main(int argc, char** argv) {
    int zone = argc > 1 ? atoi(argv[1]) : 1;
    const auto& w = Settlement::forZone(zone);
    printf("extent %.2f\n", w.playHalfExtent);
    printf("spot hub %.2f %.2f\nspot start %.2f %.2f\nspot dungeon %.2f %.2f\nspot raid %.2f %.2f\n",
           w.hub.x, w.hub.z, w.start.x, w.start.z, w.dungeon.x, w.dungeon.z, w.raid.x, w.raid.z);
    printf("spot wake %.2f %.2f\n", w.wake.x, w.wake.z);
    for (const auto& r : w.ravines) {
        printf("ravine %.2f %.2f %.2f", r.floorHalf, r.wallTo, r.streamOffset);
        for (const auto& q : r.path) printf(" %.2f %.2f", q.x, q.z);
        printf("\n");
        for (float s = 0; s < 140; s += 2) {
            auto a = Settlement::detail::along(r.path, s, r.streamOffset);
            printf("stream %.2f %.2f %.2f\n", a.x, a.z, r.streamHalf);
        }
    }
    for (const auto& st : w.stands) printf("stand %.2f %.2f %.2f %.2f %s\n", st.x, st.z, st.faceX, st.faceZ, st.name.c_str());
    for (const auto& p : w.places) {
        printf("place %.2f %.2f %.2f %s\n", p.x, p.z, p.flatRadius, p.name.c_str());
        for (const auto& f : p.fires) printf("fire %.2f %.2f\n", f.x, f.z);
        for (const auto& f : p.people) printf("person %.2f %.2f %.3f\n", f.x, f.z, f.yaw);
        for (size_t i = 0; i + 1 < p.lanes.size(); i += 2)
            printf("lane %.2f %.2f %.2f %.2f\n", p.lanes[i].x, p.lanes[i].z, p.lanes[i + 1].x, p.lanes[i + 1].z);
        for (const auto& pc : p.pieces)
            printf("piece %s %.3f %.3f %.4f %.3f %s\n", Settlement::spec(pc.piece).file, pc.x, pc.z, pc.yaw, pc.scale,
                   pc.goneAfter.empty() ? "-" : pc.goneAfter.c_str());
    }
}
