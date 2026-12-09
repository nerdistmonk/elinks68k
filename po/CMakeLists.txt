find_program(MSGFMT_EXECUTABLE msgfmt)

file(STRINGS LINGUAS linguas REGEX "^[^#]")
string(REPLACE " " ";" linguas "${linguas}")

if(MSGFMT_EXECUTABLE)
	set(mo_files "")
	foreach(lang IN LISTS linguas)
		set(mo ${CMAKE_CURRENT_BINARY_DIR}/${lang}/LC_MESSAGES/elinks.mo)
		add_custom_command(OUTPUT ${mo}
			COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_CURRENT_BINARY_DIR}/${lang}/LC_MESSAGES
			COMMAND ${MSGFMT_EXECUTABLE} -o ${mo} ${CMAKE_CURRENT_SOURCE_DIR}/${lang}.po
			DEPENDS ${lang}.po
			VERBATIM)
		install(FILES ${mo} DESTINATION ${CMAKE_INSTALL_LOCALEDIR}/${lang}/LC_MESSAGES)
		list(APPEND mo_files ${mo})
	endforeach()
	add_custom_target(elinks-gmo ALL DEPENDS ${mo_files})
else()
	message(WARNING "msgfmt not found, message catalogs will not be built")
endif()

add_custom_target(generate-potfiles
	COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/potfiles.py
	VERBATIM)

add_custom_target(generate-pot
	COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/generate_pot.py ${PROJECT_VERSION}
	DEPENDS generate-potfiles
	WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
	VERBATIM)

add_custom_target(check-po
	COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/check_po.sh
	WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
	VERBATIM)

add_custom_target(update-po
	COMMAND ${CMAKE_CURRENT_SOURCE_DIR}/update_po.sh
	DEPENDS generate-pot
	WORKING_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}
	VERBATIM)
