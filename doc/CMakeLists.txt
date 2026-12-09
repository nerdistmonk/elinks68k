configure_file(Doxyfile.in Doxyfile @ONLY)

find_program(DBLATEX_EXECUTABLE dblatex)
find_program(DOXYGEN_EXECUTABLE doxygen)
find_program(POD2HTML_EXECUTABLE pod2html)
find_program(XMLTO_EXECUTABLE xmlto)

set(doc_dir ${CMAKE_INSTALL_DOCDIR})
set(man1_dir ${CMAKE_INSTALL_MANDIR}/man1)
set(man5_dir ${CMAKE_INSTALL_MANDIR}/man5)
set(src ${CMAKE_CURRENT_SOURCE_DIR})
set(bin ${CMAKE_CURRENT_BINARY_DIR})
set(tools ${src}/tools)

set(asciidoc_env "")
if(CONFIG_REPRODUCIBLE)
	set(asciidoc_env LC_ALL=C LANGUAGE=en CONFIG_REPRODUCIBLE=1 SOURCE_DATE_EPOCH=${SOURCE_DATE_EPOCH})
endif()

# The docs run the elinks binary, so they can only be built natively.
if(CMAKE_CROSSCOMPILING)
	message(FATAL_ERROR "Documentation cannot be built when cross-compiling; use -DELINKS_DOC=OFF")
endif()
set(elinks_cmd $<TARGET_FILE:elinks>)

# Outputs built by default and installed, and outputs per alias target.
set(doc_default "")
set(doc_txt "")
set(doc_xml "")
set(doc_html "")
set(doc_pdf "")
set(doc_man "")

# doc_output(<output> [DIRECTORY] [INSTALL dir] [GROUPS g...] COMMAND ... [DEPENDS ...])
# DIRECTORY marks outputs that are directories rather than files.
function(doc_output output)
	cmake_parse_arguments(A "DIRECTORY" "INSTALL" "GROUPS;COMMAND;DEPENDS" ${ARGN})
	add_custom_command(OUTPUT ${bin}/${output}
		COMMAND ${A_COMMAND}
		DEPENDS ${A_DEPENDS}
		WORKING_DIRECTORY ${bin}
		VERBATIM)
	if(A_INSTALL)
		set(doc_default ${doc_default} ${bin}/${output} PARENT_SCOPE)
		if(A_DIRECTORY)
			install(DIRECTORY ${bin}/${output} DESTINATION ${A_INSTALL})
		else()
			install(FILES ${bin}/${output} DESTINATION ${A_INSTALL})
		endif()
	endif()
	foreach(g IN LISTS A_GROUPS)
		set(doc_${g} ${doc_${g}} ${bin}/${output} PARENT_SCOPE)
	endforeach()
endfunction()

# asciidoc_output(<output> <input> <backend> [MANPAGE] [INSTALL dir] [GROUPS g...] [DEPENDS ...])
function(asciidoc_output output input backend)
	cmake_parse_arguments(A "MANPAGE" "INSTALL" "GROUPS;DEPENDS" ${ARGN})
	if(backend STREQUAL "xhtml11")
		set(conf xhtml11.conf)
	else()
		set(conf docbook.conf)
	endif()
	set(doctype "")
	if(A_MANPAGE)
		set(doctype -d manpage)
	endif()
	set(install "")
	if(A_INSTALL)
		set(install INSTALL ${A_INSTALL})
	endif()
	doc_output(${output} ${install} GROUPS ${A_GROUPS}
		COMMAND ${CMAKE_COMMAND} -E env ${asciidoc_env}
			${tools}/asciidoc/asciidoc.py
			--no-conf -f ${tools}/asciidoc/asciidoc.conf
			-f ${tools}/asciidoc/${conf}
			-f ${src}/asciidoc.conf
			-a builddir=${bin}/
			-a elinks_version=${PROJECT_VERSION}
			-b ${backend} ${doctype}
			--unsafe -o ${bin}/${output} ${src}/${input}
		DEPENDS ${src}/${input} ${A_DEPENDS})
	foreach(v default txt xml html pdf man)
		set(doc_${v} ${doc_${v}} PARENT_SCOPE)
	endforeach()
endfunction()

if(POD2HTML_EXECUTABLE)
	doc_output(perl.html INSTALL ${doc_dir} GROUPS html
		COMMAND ${POD2HTML_EXECUTABLE} --outfile=${bin}/perl.html --infile=${src}/perl.pod
		DEPENDS ${src}/perl.pod)
	doc_output(perl-hooks.html INSTALL ${doc_dir} GROUPS html
		COMMAND ${POD2HTML_EXECUTABLE} --outfile=${bin}/perl-hooks.html
			--infile=${PROJECT_SOURCE_DIR}/contrib/perl/hooks.pl
		DEPENDS ${PROJECT_SOURCE_DIR}/contrib/perl/hooks.pl)
endif()

doc_output(features.txt INSTALL ${doc_dir} GROUPS txt
	COMMAND sh -c "\"$0\" \"$1\" > \"$2\""
		${tools}/conf2doc ${PROJECT_SOURCE_DIR}/features.conf ${bin}/features.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/features.conf)

doc_output(keymap-actions.txt GROUPS txt
	COMMAND sh -c "\"$0\" \"$1\" \"$2\" > \"$3\""
		${tools}/keys2doc ${PROJECT_SOURCE_DIR}/src/config/kbdbind.c keymap-actions.txt
		${bin}/keymap-actions.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/config/kbdbind.c)

doc_output(keymap-defaults.txt INSTALL ${doc_dir} GROUPS txt
	COMMAND sh -c "\"$0\" \"$1\" \"$2\" > \"$3\""
		${tools}/keys2doc ${PROJECT_SOURCE_DIR}/src/config/kbdbind.c keymap-defaults.txt
		${bin}/keymap-defaults.txt
	DEPENDS ${PROJECT_SOURCE_DIR}/src/config/kbdbind.c)

set(help2xml_env ${CMAKE_COMMAND} -E env LC_ALL=C LANGUAGE=en ELINKS_BINARY=$<TARGET_FILE:elinks>)

doc_output(option-command.frag.xml GROUPS xml
	COMMAND ${help2xml_env} ${tools}/help2xml ${elinks_cmd} ${bin}/option-command.frag.xml
	DEPENDS elinks)
doc_output(option-config.frag.xml GROUPS xml
	COMMAND ${help2xml_env} ${tools}/help2xml ${elinks_cmd} ${bin}/option-config.frag.xml
	DEPENDS elinks)
doc_output(option-command.frag.xhtml INSTALL ${doc_dir} GROUPS xml
	COMMAND ${help2xml_env} ${tools}/help2xml ${elinks_cmd} ${bin}/option-command.frag.xhtml
	DEPENDS elinks)
doc_output(option-config.frag.xhtml GROUPS xml
	COMMAND ${help2xml_env} ${tools}/help2xml ${elinks_cmd} ${bin}/option-config.frag.xhtml
	DEPENDS elinks)

set(keymaps ${bin}/keymap-actions.txt ${bin}/keymap-defaults.txt)

asciidoc_output(elinks.1.html elinks.1.txt xhtml11 INSTALL ${doc_dir} GROUPS html
	DEPENDS ${bin}/option-command.frag.xhtml)
asciidoc_output(elinks.conf.5.html elinks.conf.5.txt xhtml11 GROUPS html
	DEPENDS ${bin}/option-config.frag.xhtml)
asciidoc_output(elinkskeys.5.html elinkskeys.5.txt xhtml11 INSTALL ${doc_dir} GROUPS html
	DEPENDS ${keymaps})
asciidoc_output(hacking.html hacking.txt xhtml11 GROUPS html)
asciidoc_output(manual.html manual.txt xhtml11 INSTALL ${doc_dir} GROUPS html
	DEPENDS ${bin}/features.txt)

asciidoc_output(elinks.1.xml elinks.1.txt docbook MANPAGE GROUPS xml
	DEPENDS ${bin}/option-command.frag.xml)
asciidoc_output(elinks.conf.5.xml elinks.conf.5.txt docbook MANPAGE GROUPS xml
	DEPENDS ${bin}/option-config.frag.xml)
asciidoc_output(elinkskeys.5.xml elinkskeys.5.txt docbook MANPAGE GROUPS xml
	DEPENDS ${keymaps})
asciidoc_output(hacking.xml hacking.txt docbook GROUPS xml)
asciidoc_output(manual.xml manual.txt docbook GROUPS xml pdf
	DEPENDS ${bin}/features.txt)

if(XMLTO_EXECUTABLE AND ELINKS_HTMLDOC)
	doc_output(elinks.1 INSTALL ${man1_dir} GROUPS man
		COMMAND ${XMLTO_EXECUTABLE} -o ${bin} man ${bin}/elinks.1.xml
		DEPENDS ${bin}/elinks.1.xml)
	doc_output(elinks.conf.5 INSTALL ${man5_dir} GROUPS man
		COMMAND ${XMLTO_EXECUTABLE} -o ${bin} man ${bin}/elinks.conf.5.xml
		DEPENDS ${bin}/elinks.conf.5.xml)
	doc_output(elinkskeys.5 INSTALL ${man5_dir} GROUPS man
		COMMAND ${XMLTO_EXECUTABLE} -o ${bin} man ${bin}/elinkskeys.5.xml
		DEPENDS ${bin}/elinkskeys.5.xml)
	doc_output(manual.html-chunked DIRECTORY INSTALL ${doc_dir} GROUPS html
		COMMAND ${XMLTO_EXECUTABLE} -o ${bin}/manual.html-chunked html ${bin}/manual.xml
		DEPENDS ${bin}/manual.xml)
endif()

if(DBLATEX_EXECUTABLE AND ELINKS_PDFDOC)
	doc_output(manual.pdf INSTALL ${doc_dir} GROUPS pdf
		COMMAND ${DBLATEX_EXECUTABLE} ${bin}/manual.xml
		DEPENDS ${bin}/manual.xml)
endif()

if(DOXYGEN_EXECUTABLE AND ELINKS_APIDOC)
	doc_output(api DIRECTORY INSTALL ${doc_dir}
		COMMAND ${CMAKE_COMMAND} -E env OUTPUT_DIRECTORY=${bin}/
			${DOXYGEN_EXECUTABLE} ${bin}/Doxyfile
		DEPENDS ${bin}/Doxyfile)
endif()

add_custom_target(doc ALL DEPENDS ${doc_default})
add_custom_target(txt DEPENDS elinks ${doc_txt})
add_custom_target(xml DEPENDS elinks ${doc_xml})
add_custom_target(html DEPENDS elinks ${doc_html})
add_custom_target(pdf DEPENDS elinks ${doc_pdf})
add_custom_target(man DEPENDS elinks ${doc_man})
