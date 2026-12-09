#INCLUDES += $(PYTHON_CFLAGS)

target_sources(elinks PRIVATE core.c dialogs.c document.c hooks.c keybinding.c load.c menu.c open.c python.c)
