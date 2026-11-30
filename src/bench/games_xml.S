/* games.xml linked into keisho-bench, so a new target needs only the ROM. */
    .section .rodata
    .global keisho_games_xml
    .global keisho_games_xml_end
    .balign 16
keisho_games_xml:
    .incbin KEISHO_GAMES_XML
keisho_games_xml_end:
    .byte 0
    .section .note.GNU-stack,"",@progbits
