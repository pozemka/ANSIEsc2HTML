#define CATCH_CONFIG_MAIN  // This tells Catch to provide a main() - only do this in one cpp file
#include "catch.hpp"
#include "../src/ansi_esc2html.h"

#include <fstream>

//TODO: test cr, lf, crlf, etc.
//TODO: test for CSI different from SGR. Make them ignored in simpleParse

struct AE2HTestCase {
    std::string input;
    std::string expected;
};

static std::string body_start=R"(<body style="background-color:#111111;font-family:'Consolas','Droid Sans Mono',monospace; color:#eeeeee; white-space:pre">)";
static std::string body_end=R"(</body>)";
TEST_CASE( "empty strings", "[empty]" ) {
    ANSI_SGR2HTML a2h;
    SECTION( "empty string" ) {
        std::string res = a2h.simpleParse("");
        CHECK(res == body_start+body_end);
    }
    SECTION( "null string" ) {
        std::string res = a2h.simpleParse(std::string());
        CHECK(res == body_start+body_end);
    }
    SECTION( "empty param" ) {
        std::string res = a2h.simpleParse("\x1b[m");
        CHECK(res == body_start+body_end);
    }
    SECTION( "string with \\0" ) {
        std::string ab("a_b");
        ab[1] = '\0';
        std::string res = a2h.simpleParse(ab);
        CHECK(res == body_start+"ab"+body_end);
    }
    SECTION( "unsupported params" ) {
        // ideogram attributes are not supported
        std::string res = a2h.simpleParse("\x1b[62m\x1b[65m");
        CHECK(res == body_start+body_end);
    }
}

TEST_CASE( "short SGR", "[short_sgr]" ) {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"ESC[m is a reset code (0)",
            {"\x1b[1m bold \x1b[m plain",
                R"(<b> bold </b> plain)"}},
        {"empty parameter in the middle: 1;;3",
            {"\x1b[1;;3m x",
                R"(<b></b><i> x</i>)"}},
        {"empty parameter in the middle: 31;1;;4",
            {"\x1b[31;1;;4m x",
                R"(<font color="#de382b"><b></b></font><u> x</u>)"}},
        {"leading empty parameter: ;31",
            {"\x1b[;31m x",
                R"(<font color="#de382b"> x</font>)"}},
        {"trailing empty parameter: 1;",
            {"\x1b[1;m plain",
                R"(<b></b> plain)"}}
    }));
    GIVEN( section )
            THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
    SECTION( "strictParse: ESC[m closes open tags" ) {
        CHECK(a2h.strictParse("\x1b[1m bold \x1b[m plain") == body_start+"<b> bold </b> plain"+body_end);
    }
}

TEST_CASE( "out of range SGR parameters", "[out_of_range]" ) {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        // Values above 255 should be ignored. Was wrapped earlier
        {"256 is ignored",
            {"\x1b[256m x",
                R"( x)"}},
        {"a huge digit string is ignored",
            {"\x1b[99999999999999999999999m x",
                R"( x)"}},
        {"255 is valid but unsupported parameter",
            {"\x1b[255m x",
                R"( x)"}},
        {"out-of-range in the middle of a sequence: 1;256;4",
            {"\x1b[1;256;4m x",
                R"(<b><u> x</u></b>)"}},
        // An out-of-range index in 38;5;n leaves the sequence malformed; 
        // Existing 38/48 behaviour is to abandon the whole sequence.
        {"38;5;300 abandons the sequence",
            {"\x1b[38;5;300m x",
                R"( x)"}},
    }));
    GIVEN( section )
            THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
    SECTION( "strictParse ignores out-of-range too" ) {
        CHECK(a2h.strictParse("\x1b[256m x") == body_start+" x"+body_end);
    }
}

TEST_CASE( "colors", "[colors]" ) {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"basic-color: 43 yellow background",
            {"\x1b[43m yellow background \x1b[49m",
                R"(<span style="background-color:#ffc706"> yellow background </span>)"}},
        {"basic-color: 103 bright-yellow background",
            {"\x1b[103m bright-yellow background \x1b[49m",
                R"(<span style="background-color:#ffff00"> bright-yellow background </span>)"}},
        {"256-color 48 5 141 blue-pink background",
            {"\x1b[48;5;141m background color \x1b[49m",
                R"(<span style="background-color:#af87ff"> background color </span>)"}},
        {"24-bit-color: 48 245 222 179 wheat background",
            {"\x1b[48;2;245;222;179m wheat background \x1b[49m",
                R"(<span style="background-color:#f5deb3"> wheat background </span>)"}},

        {"basic-color: 34 blue foreground",
            {"\x1b[34m blue foreground \x1b[39m",
                R"(<font color="#006fb8"> blue foreground </font>)"}},
        {"basic-color: 94 bright-blue foreground",
            {"\x1b[94m bright-blue foreground \x1b[39m",
                R"(<font color="#0000ff"> bright-blue foreground </font>)"}},
        {"256-color 38;5;208 orange foreground foreground",
            {"\x1b[38;5;208m orange (256 color) foreground \x1b[39m",
                R"(<font color="#ff8700"> orange (256 color) foreground </font>)"}},
        {"24-bit-color: 38 47 79 79 DarkSlateGray foreground",
            {"\x1b[38;2;47;79;79m DarkSlateGray foreground \x1b[39m",
                R"(<font color="#2f4f4f"> DarkSlateGray foreground </font>)"}}
    }));
    GIVEN( section )
            THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}

TEST_CASE( "formatting", "[format]" ) {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"bold",
            {"\x1b[1m bold TEXT \x1b[22m",
                R"(<b> bold TEXT </b>)"}},
        {"italic",
            {"\x1b[3m italic \x1b[23m",
                R"(<i> italic </i>)"}},
        {"underline",
            {"\x1b[4m underline \x1b[24m",
                R"(<u> underline </u>)"}},
        {"crossed-out",
            {"\x1b[9m crossed-out \x1b[29m",
                R"(<s> crossed-out </s>)"}}
    }));
    GIVEN( section )
            THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}

TEST_CASE( "mixed", "[mixed]" ) {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"bg+fg colors",
            {"\x1b[42;36m green bg cyan fg \x1b[39;49m",
                R"(<span style="background-color:#39b54a"><font color="#2cb5e9"> green bg cyan fg </font></span>)"}},
        {"bg+fg+bold",
            {"\x1b[38;5;208;48;5;141;1m EvErYtHiNg \x1b[0m",
                R"(<font color="#ff8700"><span style="background-color:#af87ff"><b> EvErYtHiNg </b></span></font>)"}},
        {"fg+bg then fg",
            {"\x1b[36;42mE\x1b[35mxit",
                R"(<font color="#2cb5e9"><span style="background-color:#39b54a">E<font color="#762671">xit</font></span></font>)"}},
        {"bg+fg then fg",
            {"\x1b[46;32mE\x1b[35mxit",
                R"(<span style="background-color:#2cb5e9"><font color="#39b54a">E<font color="#762671">xit</font></font></span>)"}},
        {"bold then reset then bold",
            {"\x1b[1m bold \x1b[0m not bold \x1b[1m bold \x1b[0m",
                R"(<b> bold </b> not bold <b> bold </b>)"}}
    }));
    GIVEN( section )
    THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}

TEST_CASE( "complex", "[complex]") {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"24-bit-color: 38 255 85 127 pink 🐨 coala",
            {"\x1b[38;2;255;85;127m pink 🐨 coala \x1b[39m",
            R"(<font color="#ff557f"> pink 🐨 coala </font>)"}},
        {"24-bit-color: 38 255 85 127 pink 🐨 coala",
            {"\x1b[38;2;25;85;127m capry blue Приве́т नमस्ते שָׁלוֹם mixed locales \x1b[39m",
            R"(<font color="#19557f"> capry blue Приве́т नमस्ते שָׁלוֹם mixed locales </font>)"}}
    }));
    GIVEN( section )
    THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}

TEST_CASE("triple formatting combination", "[triple_format]") {
    ANSI_SGR2HTML a2h;
    SECTION("bold+italic+underline") {
        std::string input = "\x1b[1;3;4m triple \x1b[22;23;24m";
        std::string expected = "<b><i><u> triple </u></i></b>";
        CHECK(a2h.simpleParse(input) == body_start + expected + body_end);
    }
    SECTION("all formatting with color") {
        std::string input = "\x1b[1;3;4;9;31;42m all \x1b[0m";
        std::string expected = "<b><i><u><s><font color=\"#de382b\"><span style=\"background-color:#39b54a\"> all </span></font></s></u></i></b>";
        CHECK(a2h.simpleParse(input) == body_start + expected + body_end);
    }
}

// NOTE: HTML produced from bad input is valid but not matching input.
TEST_CASE( "basic bad inputs for simpleParse", "[basic_bad_simple]") {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"Not closed parameter",
            {"\x1b[48;5;141m background color ",
                R"(<span style="background-color:#af87ff"> background color </span>)"}},
        {"Wrong close parameter",
            {"\x1b[42m open bg close fg \x1b[39m",
                R"(<span style="background-color:#39b54a"> open bg close fg </span>)"}},
        {"Close without open",
            {"close fg \x1b[39m aaa",
                R"(close fg  aaa)"}},
        {"bg+fg colors wrong close order",
            {"\x1b[42;36m green bg cyan fg \x1b[49;39m",
                R"(<span style="background-color:#39b54a"><font color="#2cb5e9"> green bg cyan fg </font></span>)"}},
        {"bg+fg+bold then fg+bold",
            {"\x1b[38;5;208;48;5;141;1m EvErYtHiNg \x1b[49m EvErYtHiNg but background",
                R"(<font color="#ff8700"><span style="background-color:#af87ff"><b> EvErYtHiNg </b> EvErYtHiNg but background</span></font>)"}},

        {"broken sgrs",
            {"\x1b[62\x1b[65aaa",
                R"()"}},
        {"broken sgrs then close then text",
            {"\x1b[62\x1b[65aaambbb",
                R"(bbb)"}},
        {"broken sgr then correct one",
            {"\x1b[31\x1b[32m aaa",
                R"(<font color="#39b54a"> aaa</font>)"}}
    }));
    GIVEN( section )
    THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}


// NOTE: HTML produced from bad input is valid and matching input but not always optimal.
TEST_CASE( "basic bad inputs for strictParse", "[basic_bad_strict]") {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"Not closed parameter",
            {"\x1b[48;5;141m background color ",
                R"(<span style="background-color:#af87ff"> background color </span>)"}},
        {"Wrong close parameter",
            {"\x1b[42m open bg close fg \x1b[39m",
                R"(<span style="background-color:#39b54a"> open bg close fg </span>)"}},
        {"Close without open",
            {"close fg \x1b[39m aaa",
                R"(close fg  aaa)"}},                                                                   
        {"bg+fg colors wrong close order",
            {"\x1b[42;36m green bg cyan fg \x1b[49;39m",
                R"(<span style="background-color:#39b54a"><font color="#2cb5e9"> green bg cyan fg </font></span><font color="#2cb5e9"></font>)"}},  //rare example of reopening tags at the end
        {"bg+fg+bold then fg+bold",
            {"\x1b[38;5;208;48;5;141;1m EvErYtHiNg \x1b[49m EvErYtHiNg but background",
                R"(<font color="#ff8700"><span style="background-color:#af87ff"><b> EvErYtHiNg </b></span><b> EvErYtHiNg but background</b></font>)"}},

        {"broken sgrs",
            {"\x1b[62\x1b[65aaa",
                R"()"}},
        {"broken sgrs then close then text",
            {"\x1b[62\x1b[65aaambbb",
                R"(bbb)"}},
        {"broken sgr then correct one",
            {"\x1b[31\x1b[32m aaa",
                R"(<font color="#39b54a"> aaa</font>)"}}
    }));
    GIVEN( section )
    THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.strictParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}

TEST_CASE( "Unsupported CSIs for simpleParse", "[unsupported_csi_simple]") {
    ANSI_SGR2HTML a2h;
    auto [section, test_case] = GENERATE( table<std::string, AE2HTestCase>({
        {"unsupported CSI: 128",
            {"\x1b[128m unsupported \x1b[49m",
                R"( unsupported )"}},
        {"Unsupported CSI n A",
            {"\x1b[9A", ""}},
        {"Unsupported CSI n;m H",
            {"\x1b[1;5H", ""}},
        {"Unsupported CSI n A + bold",
            {"\x1b[9A\x1b[1m bold TEXT \x1b[22m", R"(<b> bold TEXT </b>)"}}
    }));
    GIVEN( section )
    THEN( "output should be " << test_case.expected ) {
        CHECK(a2h.simpleParse(test_case.input) == body_start+test_case.expected+body_end);
    }
}


TEST_CASE("malformed SGR sequences", "[malformed]") {
    ANSI_SGR2HTML a2h;
    SECTION("partial escape") {
        CHECK(a2h.simpleParse("\x1b[") == body_start + body_end);
        CHECK(a2h.simpleParse("\x1b[3") == body_start + body_end);
    }
    SECTION("incomplete color codes") {
        CHECK(a2h.simpleParse("\x1b[38;") == body_start + body_end);
        CHECK(a2h.simpleParse("\x1b[38;5;") == body_start + body_end);
        CHECK(a2h.simpleParse("\x1b[38;2;255;") == body_start + body_end);
    }
    SECTION("multiple resets") {
        CHECK(a2h.simpleParse("\x1b[0m\x1b[0m\x1b[0m") == body_start + body_end);
    }
}

TEST_CASE( "strict and simple. no throw test", "[no_throw]") {
    ANSI_SGR2HTML a2h;
    auto test_case = GENERATE( 
        "\x1b[128m unsupported \x1b[49m",
        "\x1b[9A",
        "\x1b[1;5H",
        "\x1b[9A\x1b[1m bold TEXT \x1b[22m",
        "\x1b[48;5;141m background color ",
        "\x1b[42m open bg close fg \x1b[39m",
        "close fg \x1b[39m aaa",
        "\x1b[42;36m green bg cyan fg \x1b[49;39m",
        "\x1b[38;5;208;48;5;141;1m EvErYtHiNg \x1b[49m EvErYtHiNg but background",
        "\x1b[62\x1b[65aaa",
        "\x1b[62\x1b[65aaambbb",
        "\x1b[31\x1b[32m aaa",
        R"([42;36m green bg cyan fg [49;39m [38;5;208;48;5;141;1m EvErYtHiNg [49m EvErYtHiNg but background)"
    );
    SECTION( "simpleParse" ) {
        REQUIRE_NOTHROW(a2h.simpleParse(test_case));
    }
    SECTION( "strictParse" ) {
        REQUIRE_NOTHROW(a2h.strictParse(test_case));
    }
    SECTION( "simpleParse then strictParse" ) {
        REQUIRE_NOTHROW(a2h.simpleParse(test_case));
        REQUIRE_NOTHROW(a2h.strictParse(test_case));
    }
    SECTION( "strictParse then simpleParse" ) {
        REQUIRE_NOTHROW(a2h.strictParse(test_case));
        REQUIRE_NOTHROW(a2h.simpleParse(test_case));
    }
}

// TODO: test cr, lf, crlf, etc. (For now CR is silently ignored, LF converted to <br />)

TEST_CASE("line endings", "[lineendings]") {
    ANSI_SGR2HTML a2h;
    SECTION("LF only") {
        // LF is converted to <br />
        CHECK(a2h.simpleParse("hello\nworld") == body_start + "hello<br />world" + body_end);
    }
    SECTION("CRLF") {
        // CR is ignored, LF converted to <br /> (CRLF becomes single <br />)
        CHECK(a2h.simpleParse("hello\r\nworld") == body_start + "hello<br />world" + body_end);
    }
    SECTION("CR alone") {
        // CR is silently ignored (no output)
        CHECK(a2h.simpleParse("hello\rworld") == body_start + "helloworld" + body_end);
    }
}
