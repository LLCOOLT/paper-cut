/* The language and the names of the text on the screen (port/include/port/shown_text.h). */
#include "port/shown_text.h"
#include "port/text_language.h"

#include "mario/mariost.h"
#include "version.h"

#include <string.h>

int portShownLanguage(const char* text) {
    int language = gp != NULL ? (int)gp->language : 1;
#if VERSION >= VERSION_US
    if (language != 0) {
        const char* dir = portTextLanguageDir();
        if (dir != NULL) {
            language = !strcmp(dir, "DE") ? 2 : !strcmp(dir, "FR") ? 3 : !strcmp(dir, "SP") ? 4 : !strcmp(dir, "IT") ? 5
                     : language;
        }
        if (text != NULL && (strstr(text, "<AN>") != NULL || strstr(text, "<AN_ITEM>") != NULL)) {
            language = 1;
        }
    }
#else
    (void)text;
#endif
    return language;
}

int portTypedAnswerIs(const char* typed, const char* own, const char* shown, const char* only) {
    if (typed == NULL) {
        return 0;
    }
    if (only != NULL && only[0] != '\0') {
        return strcmp(typed, only) == 0;
    }
    return (own != NULL && strcmp(typed, own) == 0) || (shown != NULL && shown[0] != '\0' && strcmp(typed, shown) == 0);
}
