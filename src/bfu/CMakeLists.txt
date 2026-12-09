target_sources(elinks PRIVATE button.c checkbox.c dialog.c group.c hierbox.c hotkey.c inpfield.c inphist.c listbox.c listmenu.c menu.c msgbox.c style.c text.c widget.c)
if(CONFIG_LEDS)
	target_sources(elinks PRIVATE leds.c)
endif()
