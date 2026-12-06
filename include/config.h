#ifndef CONFIG_H
#define CONFIG_H

#include "common.h"

/* Default configuration values */
#define DEFAULT_SERVER_HOST "127.0.0.1"
#define DEFAULT_OUTPUT_FILE "output/result.json"
#define MAX_RESOURCES 10

/* Resource list for testing */
typedef struct {
    Resource resources[MAX_RESOURCES];
    int count;
} ResourceList;

/* Initialize default configuration */
void config_init(SimConfig *config);

/* Parse command line arguments */
bool config_parse_args(SimConfig *config, int argc, char *argv[]);

/* Print usage information */
void config_print_usage(const char *program);

/* Print current configuration */
void config_print(const SimConfig *config);

/* Initialize default resource list */
void resource_list_init(ResourceList *list);

/* Get resource by index */
const Resource* resource_list_get(const ResourceList *list, int index);

/* Get resource count */
int resource_list_count(const ResourceList *list);

#endif /* CONFIG_H */
