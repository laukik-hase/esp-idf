set(srcs "tlsf/heap_tlsf.c"
         "multi_heap.c")

set(include_dirs  "include" "tlsf")

idf_component_register(SRCS ${srcs}
                       INCLUDE_DIRS ${include_dirs}
                       PRIV_REQUIRES esp_tee)
