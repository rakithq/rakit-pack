/* A minimal host written in C. */
#include "rakit_pack.h"

#include <stdio.h>

int main(void) {
    if (rkpk_get_version() != RKPK_VERSION) {
        fprintf(stderr, "library version does not match header version\n");
        return 1;
    }
    /* The C linkage of the build options function. */
    (void)rkpk_get_build_options();
    return 0;
}
