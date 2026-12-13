#include <stdio.h>
#include <sys/slog2.h>
#include "sdv_log.h"

static slog2_buffer_t events;
void sdv_log_init(void)
{
    slog2_buffer_set_config_t config = {0};
    config.buffer_set_name = "qnxsdv_v2v";
    config.num_buffers = 1;
    config.verbosity_level = SLOG2_INFO;
    config.buffer_config[0].buffer_name = "control";
    config.buffer_config[0].num_pages = 2;
    if (slog2_register(&config, &events, 0) != 0)
        perror("slog2 registration");
}

void sdv_log_notice(const char *message)
{
    if (events && slog2c(events, 0, SLOG2_INFO, message) == 0) return;
    fprintf(stderr, "%s\n", message);
}
