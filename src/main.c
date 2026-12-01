#include "ims.h"
#include <stdio.h>

int main(void) {
    IMSContext ctx;
    ims_init(&ctx, "data", "exports");

    if (!ims_load_all(&ctx)) {
        printf("Initializing fresh Invoice Management System database...\n");
        ims_seed_defaults(&ctx);
        ims_save_all(&ctx);
    } else {
        int escalated = ims_refresh_overdue_statuses(&ctx);
        if (escalated > 0) {
            printf("Notice: %d invoice(s) automatically flagged as Overdue.\n", escalated);
            ims_save_all(&ctx);
        }
    }

    ims_run_cli(&ctx);

    ims_save_all(&ctx);
    ims_destroy(&ctx);
    return 0;
}

