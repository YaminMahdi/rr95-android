#ifndef RR95_PROGRAM_FOLDER_H
#define RR95_PROGRAM_FOLDER_H

#include <SDL3/SDL.h>
#include <stdlib.h>

/* The folder that holds rr95data, as a native path. */
static inline const char *rr95_program_folder(void)
{
#ifdef __ANDROID__
    /* An app's program is a shared library, so its activity unpacks the files and names the folder. */
    const char *home = getenv("RR95_HOME");
    if (home && *home) return home;
#endif
    return SDL_GetBasePath();
}

#endif
