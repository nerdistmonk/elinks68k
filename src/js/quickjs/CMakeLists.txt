target_sources(elinks PRIVATE attr.c attributes.c collection.c console.c css.c customevent.c dataset.c document.c domparser.c domrect.c element.c event.c form.c forms.c fragment.c heartbeat.c history.c image.c implementation.c input.c keyboard.c localstorage.c location.c mapa.c message.c navigator.c node.c nodelist.c nodelist2.c performance.c screen.c style.c text.c tokenlist.c unibar.c url.c urlsearchparams.c window.c xhr.c)

if(CONFIG_OS_MACOS)
	# QuickJS's cutils.h (input.c's copy) without threads, clock_gettime
	# or atomics, as third_party/quickjs-ng is built on the Mac.
	set_source_files_properties(input.c TARGET_DIRECTORY elinks
		PROPERTIES COMPILE_DEFINITIONS __DJGPP)
endif()
