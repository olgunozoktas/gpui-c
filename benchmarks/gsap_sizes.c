/* Compile against the exact private headers used to build the adapter. */
#include "gsap.h"
#include <stdio.h>

int main(void) {
    printf("{\"tween\":%zu,\"engine\":%zu,\"small\":%zu,\"default\":%zu}\n",
           sizeof(gsap_tween_t), sizeof(gsap_engine_t),
           gsap_engine_required_bytes(64, 256, 128, 256),
           gsap_engine_required_bytes(1024, 2048, 128, 2048));
    return 0;
}
