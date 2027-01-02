#ifndef GPWN_CONFIG_H_
#define GPWN_CONFIG_H_

#ifdef GPWN_DEBUG
    #ifndef EXPORT_SYM
        #define EXPORT_SYM
    #endif
    #define GPWN_BKND __attribute__((visibility("default")))
#else
    #define GPWN_BKND __attribute__((visibility("hidden")))
#endif

#ifdef EXPORT_SYM
    #define GPWNAPI __attribute__((visibility("default")))
#else
    #define GPWNAPI __attribute__((visibility("hidden")))
#endif

#endif
