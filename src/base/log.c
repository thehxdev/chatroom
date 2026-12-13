enum {
    LOGLEVEL_ERROR,
    LOGLEVEL_WARN,
    LOGLEVEL_INFO,
    LOGLEVEL_DEBUG,

    __LOGLEVEL_COUNT,
};

#define LL_ERR  LOGLEVEL_ERROR
#define LL_WRN  LOGLEVEL_WARN
#define LL_INF  LOGLEVEL_INFO
#define LL_DBG  LOGLEVEL_DEBUG

extern int log_level;
extern char *log_level_str[__LOGLEVEL_COUNT];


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

static inline void set_log_level(int level) {
    log_level = (level <= LL_DBG) ? level : LL_DBG;
}

static inline char *log_path_file_name(const char *path) {
    if (strrchr(path, PATH_SEPERATOR) != NULL)
        return strrchr(path, PATH_SEPERATOR) + 1;
    return (char*)path;
}

static inline int log_level_from_str(const char *str) {
    if (strcmp(str, "error") == 0)
        return LL_ERR;
    else if (strcmp(str, "warning") == 0)
        return LL_WRN;
    else if (strcmp(str, "info") == 0)
        return LL_INF;
    return LL_DBG;
}

#define log_logf(level, fmt, ...)   \
    do { \
        if (log_level >= (level)) { \
            fprintf(stderr, "[%s] %s:%d - " fmt "\n", log_level_str[(level)], log_path_file_name(__FILE__), __LINE__, ##__VA_ARGS__); \
        } \
    } while (0)

#define log_perror(fmt, ...) \
    fprintf(stderr, "[%s] %s:%d - " fmt ": %s\n", log_level_str[LOGLEVEL_ERROR], log_path_file_name(__FILE__), __LINE__, ##__VA_ARGS__, strerror(errno)); \

#define log_do(lvl, blk) \
    do { \
        if (log_level >= (lvl)) { \
            do { blk; } while (0); \
        } \
    } while (0)

#define log_todo(msg) \
    do { \
        fprintf(stderr, "[TODO] %s:%s:%d - " msg "\n", __func__, log_path_file_name(__FILE__), __LINE__); \
        abort(); \
    } while (0)

#define log_e(fmt, ...) log_logf(LOGLEVEL_ERROR, fmt, ##__VA_ARGS__)
#define log_w(fmt, ...) log_logf(LOGLEVEL_WARN,  fmt, ##__VA_ARGS__)
#define log_i(fmt, ...) log_logf(LOGLEVEL_INFO,  fmt, ##__VA_ARGS__)
#define log_d(fmt, ...) log_logf(LOGLEVEL_DEBUG, fmt, ##__VA_ARGS__)