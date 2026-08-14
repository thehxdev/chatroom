#include <string.h>
#include "log.h"

#ifdef _WIN32
    #define PATH_SEPERATOR  '\\'
#else
    #define PATH_SEPERATOR  '/'
#endif

int log_level = LL_ERR;
char *log_level_str[__LOGLEVEL_COUNT] = {
    [LOGLEVEL_ERROR] = "ERR",
    [LOGLEVEL_WARN]  = "WRN",
    [LOGLEVEL_INFO]  = "INF",
    [LOGLEVEL_DEBUG] = "DBG",
};

void log_level_set(int level) {
    log_level = (level <= LL_DBG) ? level : LL_DBG;
}

char *log_path_file_name(const char *path) {
    if (strrchr(path, PATH_SEPERATOR) != NULL)
        return strrchr(path, PATH_SEPERATOR) + 1;
    return (char*)path;
}

int log_level_from_str(const char *str) {
    if (strcmp(str, "error") == 0)
        return LL_ERR;
    else if (strcmp(str, "warning") == 0)
        return LL_WRN;
    else if (strcmp(str, "info") == 0)
        return LL_INF;
    return LL_DBG;
}
