// sonar-override: psov3 .text:0x800FA2A0 portability
// The loader copied eight 4-byte words of the caller's context for the callback (AsyncFileRead.cpp:151), the
// console's size of its largest context, a model's BmlModelLoadRequest (BmlResource.cpp:817-825). On the host that
// context is 0x30 bytes and its last two fields, the model's entry and the file's size, were lost: the player's body
// and head models never loaded (include/pso/system/AsyncFileRead.h, which widens the request's params to hold it,
// says how it was measured). Here the context is copied by its own size, known from the callback it is for: a model's
// for LoadBinModelCallBack, a motion's for LoadBinMotionCallBack (BmlResource.cpp:760-766), which also no longer reads
// past the motion's 0x10 bytes, and the console's eight words for any other. Retired by the decompilation copying
// sizeof the context (or sizing params by it), if the function still matches.
s32 create_named_entry(const char *name, void *buffer, AsyncFileReadCallback callback, const void *params, void **request) {
    AsyncFileReadRequest *entry;
    AdxfHandle *file;

    if (request != NULL) {
        *request = NULL;
    }
    file = ADXF_Open(name, 0);
    if (file == 0) {
        return -2;
    }
    entry = static_cast<AsyncFileReadRequest *>(alloc_from_heap(sizeof(AsyncFileReadRequest)));
    if (entry != NULL) {
        entry = link_into_list(entry);
    }
    strncpy(entry->name, name, sizeof(entry->name));
    entry->flags = 1;
    entry->dst = static_cast<u8 *>(buffer);
    entry->size = ADXF_GetFsizeByte(file);
    entry->count = ADXF_GetFsizeSct(file);
    ADXF_Close(file);
    entry->completion = NULL;
    entry->callback = callback;
    if (callback != NULL) {
        if (callback == reinterpret_cast<AsyncFileReadCallback>(LoadBinModelCallBack)) {
            memcpy(entry->params, params, sizeof(BmlModelLoadRequest));
        } else if (callback == reinterpret_cast<AsyncFileReadCallback>(LoadBinMotionCallBack)) {
            memcpy(entry->params, params, sizeof(BmlMotionLoadRequest));
        } else {
            move_words(entry->params, params, 8);
        }
    }
    if (request != NULL) {
        *request = entry;
    }
    return entry->size;
}
