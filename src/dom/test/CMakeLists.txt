set(dom_srcs
	../configuration.c ../node.c ../select.c ../stack.c ../scanner.c ../css/scanner.c)

elinks_test_program(html-mangle SOURCES html-mangle.c ${dom_srcs}
	DEFS HAVE_CONFIG_H INCLUDES . ../.. ../../..)

elinks_test_program(sgml-parser SOURCES sgml-parser.c ${dom_srcs}
	../sgml/dump.c ../sgml/parser.c ../sgml/scanner.c ../sgml/sgml.c
	../sgml/docbook/docbook.c ../sgml/html/html.c ../sgml/rss/rss.c ../sgml/xbel/xbel.c
	DEFS HAVE_CONFIG_H INCLUDES . ../.. ../../..)

foreach(t dom-configuration-basic sgml-dump-basic sgml-parser-basic sgml-parser-error
		sgml-parser-incomplete sgml-parser-incremental sgml-parser-lines sgml-parser-random)
	elinks_script_test(${t} test-${t} SERIAL)
endforeach()
