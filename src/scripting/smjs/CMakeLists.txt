#INCLUDES += $(SPIDERMONKEY_CFLAGS)

target_sources(elinks PRIVATE smjs.cpp core.cpp global_object.cpp hooks.cpp elinks_object.cpp cache_object.cpp view_state_object.cpp action_object.cpp bookmarks.cpp globhist.cpp keybinding.cpp load_uri.cpp session_object.cpp terminal_object.cpp)
