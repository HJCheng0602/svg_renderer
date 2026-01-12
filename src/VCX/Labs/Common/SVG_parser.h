#pragma once
#include <vector>
#include <string>
#include <iostream>
#include <cctype>
#include <cstdlib>
#include <map>
#include <imgui.h>
#include "TextEditor.h"

enum ShapeType {
    Shape_Unknown,
    Shape_Rect,
    Shape_Circle,
    Shape_Line,
    Shape_Ellipse,
    Shape_Polygon,
    Shape_Polyline,
    Shape_Path
};

struct SvgShape {
    ShapeType type = Shape_Unknown;
    float x = 0, y = 0;
    float w = 0, h = 0;   
    float r = 0;          
    float x2 = 0, y2 = 0;
    // black
    unsigned int color = 0xFF000000;
    unsigned int strokeColor = 0xFF000000;

    float strokeWidth = 1.0f;
    float strokeOpacity = 1.0f;

    std::vector<std::pair<float, float>> points;
    std::vector<std::vector<std::pair<float, float>>> subPaths;
};

struct Cursor {
    const char* ptr;
    int line = 0;
    int col = 0;

    Cursor(const char* input) : ptr(input) {}

    bool IsEnd() const { return *ptr == '\0'; }
    
    char Peek() const { return *ptr; }

    void Advance();

    void SkipWhitespace();

    void ReportError(const std::string& msg, TextEditor::ErrorMarkers& errorMarkers) const;
};
class SvgParser {
public:
    float canvas_w = 720.0f;
    float canvas_h = 720.0f;
    std::vector<SvgShape> shapes;

    void Parse(const std::string& xmlContent);
    TextEditor* editor = nullptr;
    void set_editor(TextEditor& ed) {
        editor = &ed;
    }
    TextEditor::ErrorMarkers _errorMarkers;
private:
    enum State {
        STATE_TAG_NAME,
        STATE_ATTR_NAME,
        STATE_EXPECT_EQUALS,
        STATE_EXPECT_QUOTE,
        STATE_ATTR_VALUE,
        STATE_TAG_END
    };
    void ParseElement(Cursor& cursor);
    void SkipToNextAttribute(Cursor& cursor);
    SvgShape CreateShape(const std::string& tagName, std::map<std::string, std::string>& attrs, Cursor& cursor);
};