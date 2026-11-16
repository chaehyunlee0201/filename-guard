#include "search.h"

#include <errno.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

void candidate_list_free(CandidateList *list)
{
    free(list->items);
    *list = (CandidateList){0};
}

static int compare_candidates(const void *left, const void *right)
{
    const Candidate *a = left;
    const Candidate *b = right;

    if (a->type != b->type)
        return a->type < b->type ? -1 : 1;

    if (a->file_index == b->file_index)
        return 0;

    return a->file_index < b->file_index ? -1 : 1;
}

int find_candidates(const FileList *files, const char *name,
                    CandidateList *result)
{
    if (files == NULL || name == NULL || result == NULL) {
        errno = EINVAL;
        return -1;
    }

    if (name[0] == '\0' || strchr(name, '/') != NULL ||
        result->items != NULL || result->count != 0 ||
        (files->count > 0 && files->items == NULL)) {
        errno = EINVAL;
        return -1;
    }

    if (files->count == 0)
        return 0;

    if (files->count > SIZE_MAX / sizeof(Candidate)) {
        errno = ENOMEM;
        return -1;
    }

    Candidate *items = malloc(files->count * sizeof(*items));
    if (items == NULL)
        return -1;

    size_t count = 0;

    for (size_t i = 0; i < files->count; i++) {
        SimilarityType type =
            compare_names(name, files->items[i].name);

        if (type == SIM_NONE)
            continue;

        items[count++] = (Candidate){
            .file_index = i,
            .type = type
        };
    }

    if (count == 0) {
        free(items);
        return 0;
    }

    if (count > 1)
        qsort(items, count, sizeof(*items), compare_candidates);

    result->items = items;
    result->count = count;
    return 0;
}
