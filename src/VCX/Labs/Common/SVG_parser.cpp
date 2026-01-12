#include "SVG_parser.h"
#include <sstream>


static float SafeStof(const std::string& str, float defaultVal = 0.0f)
{
    if (str.empty()) return defaultVal;
    try {
        
        size_t idx;
        float val = std::stof(str, &idx);
        return val;
    } 
    catch (const std::invalid_argument& e) {
        
        return defaultVal;
    }
    catch (const std::out_of_range& e) {
        
        return defaultVal;
    }
}

static uint32_t ApplyOpacity(uint32_t color, float opacity) {
    if (opacity < 0.0f) opacity = 0.0f;
    if (opacity > 1.0f) opacity = 1.0f;
    
    uint32_t alpha = (color >> 24) & 0xFF;
    alpha = static_cast<uint32_t>(alpha * opacity);
    
    return (alpha << 24) | (color & 0x00FFFFFF);
}

uint32_t SafeParseColor(const std::string& str, uint32_t defaultColor = 0xFF000000)
{
    if (str.empty()) return defaultColor;
    if (str == "none") {
        return 0x00000000; 
    }

    std::string hexStr = str;
    if (hexStr[0] == '#') {
        hexStr = hexStr.substr(1);
    }

    try {
        size_t idx;
        unsigned long val = std::stoul(hexStr, &idx, 16);
        if (val <= 0xFFFFFF) {
            val |= 0xFF000000; 
        }
        return static_cast<uint32_t>(val);
    } 
    catch (...) {
        return defaultColor;
    }
}


void Cursor::Advance()
{
    if(IsEnd())
        return;
    if(*ptr == '\n') 
    {
        line ++;
        col = 0;
    }
    ptr ++;
    col ++;
}
void Cursor::SkipWhitespace()
{
    while(!IsEnd() && std::isspace(Peek()))
    {
        Advance();
    }
}

void Cursor::ReportError(const std::string& msg, TextEditor::ErrorMarkers& errorMarkers) const
{
    errorMarkers[line + 1] += msg;
    errorMarkers[line + 1] += "\n";
}


void SvgParser::Parse(const std::string& xmlcontent)
{

    TextEditor::ErrorMarkers errorMarkers;
    _errorMarkers = errorMarkers;
    editor->SetErrorMarkers(_errorMarkers);
    shapes.clear();
    Cursor cursor(xmlcontent.c_str());
    while (!cursor.IsEnd())
    {
        cursor.SkipWhitespace();
        if(cursor.Peek() == '<')
        {
            cursor.Advance();
            if(cursor.Peek() == '/' || cursor.Peek() == '?' || cursor.Peek() == '!')
            {
                while (!cursor.IsEnd() && cursor.Peek() != '>')
                {
                    cursor.Advance();
                }
                if(!cursor.IsEnd())
                    cursor.Advance();
                continue;
            }
            ParseElement(cursor);
        }
        else
        {
            cursor.Advance();
        }
    }
    editor->SetErrorMarkers(_errorMarkers);

    
}

void SvgParser::SkipToNextAttribute(Cursor& cursor)
{
    while (!cursor.IsEnd())
    {
        char c = cursor.Peek();
        if (isspace(c) || c == '>' || c == '/')
        {
            break;
        }
        cursor.Advance();
    }
}

void SvgParser::ParseElement(Cursor& cursor)
{
    
    State state = STATE_TAG_NAME;
    std::string tagName;
    std::string attrKey;
    std::string attrVal;


    std::map<std::string, std::string> attributes;

    while (!cursor.IsEnd() && state != STATE_TAG_END)
    {
        char c = cursor.Peek();
        
        if (state != STATE_TAG_NAME && state != STATE_ATTR_VALUE && (c == '>' || c == '/')) {
            if (state != STATE_ATTR_NAME) { 
                 cursor.ReportError("Unexpected end of tag. Attribute incomplete.", _errorMarkers);
            }
            state = STATE_TAG_END;
            if (c == '>') cursor.Advance();
            continue; 
        }

        switch (state)
        {
            case STATE_TAG_NAME:
                if(isspace(c)) { state = STATE_ATTR_NAME; cursor.Advance(); }
                else if(c == '>') { state = STATE_TAG_END; cursor.Advance(); }
                else if(c == '/') { state = STATE_TAG_END; cursor.Advance(); }
                else { tagName += c; cursor.Advance(); }
                break;

            case STATE_ATTR_NAME:
                if(isspace(c))
                {
                    cursor.Advance();
                }
                else if(c == '>' || c == '/') 
                {
                    state = STATE_TAG_END;
                    if(c == '>') cursor.Advance();
                }
                else if(c == '=')
                {
                    cursor.ReportError("Unexpected '='. Missing attribute name.", _errorMarkers);
                    cursor.Advance(); 
                }
                else
                {
                    attrKey = c;
                    cursor.Advance();
                    while (!cursor.IsEnd())
                    {
                        char next = cursor.Peek();
                        if(next == '=' || isspace(next) || next == '>' || next == '/') break;
                        attrKey += next;
                        cursor.Advance();
                    }
                    state = STATE_EXPECT_EQUALS;
                }
                break;

            case STATE_EXPECT_EQUALS:
                if(isspace(c)) cursor.Advance();
                else if(c == '=')
                {
                    state = STATE_EXPECT_QUOTE;
                    cursor.Advance();
                }
                else
                {
                    cursor.ReportError("Expected '=' after attribute name '" + attrKey + "'", _errorMarkers);
                    SkipToNextAttribute(cursor);
                    state = STATE_ATTR_NAME; 
                }
                break;

            case STATE_EXPECT_QUOTE:
                if(isspace(c)) cursor.Advance();
                else if(c == '"')
                {
                    state = STATE_ATTR_VALUE;
                    attrVal.clear();
                    cursor.Advance();
                }
                else
                {
                    cursor.ReportError("Expected '\"' for attribute '" + attrKey + "'", _errorMarkers);
                    SkipToNextAttribute(cursor);
                    state = STATE_ATTR_NAME; 
                }
                break;

            case STATE_ATTR_VALUE:
                 if(c == '"') {
                    attributes[attrKey] = attrVal;
                    state = STATE_ATTR_NAME;
                    cursor.Advance();
                 } else {
                    attrVal += c;
                    cursor.Advance();
                 }
                break;
        }
    }
    if (tagName == "svg")
    {
        if (attributes.count("width")) canvas_w = SafeStof(attributes["width"]);
        if (attributes.count("height")) canvas_h = SafeStof(attributes["height"]);
        return; 
    }
    CreateShape(tagName, attributes, cursor);
}

void ParsePoints(const std::string& pointStr, std::vector<std::pair<float, float>>& points) {
    std::stringstream ss(pointStr);
    float x, y;
    char comma;
    while(ss >> x) {
        if (ss.peek() == ',') ss.ignore(); 
        ss >> y;
        if (ss.peek() == ',') ss.ignore();
        points.push_back({x, y});
    }
}
void TessellateCubicBezier(
    float x0, float y0, float x1, float y1, 
    float x2, float y2, float x3, float y3, std::vector<std::pair<float, float>>& points) 
{
    constexpr int SEGMENTS = 20; 
    
    for (int i = 1; i <= SEGMENTS; ++i) {
        float t = static_cast<float>(i) / SEGMENTS;
        float u = 1.0f - t;
        float u2 = u * u;
        float u3 = u2 * u;
        float t2 = t * t;
        float t3 = t2 * t;

        float px = u3 * x0 + 3 * u2 * t * x1 + 3 * u * t2 * x2 + t3 * x3;
        float py = u3 * y0 + 3 * u2 * t * y1 + 3 * u * t2 * y2 + t3 * y3;
        
        points.push_back({px, py});
    }
}


void ParsePathData(const std::string& d, std::vector<std::vector<std::pair<float, float>>>& subPaths) {
    std::stringstream ss(d);
    char cmd;
    float currentX = 0, currentY = 0;
    float startX = 0, startY = 0; 

    if (subPaths.empty()) subPaths.push_back({});
    
    while (ss >> cmd) {
        auto* currentPath = &subPaths.back();

        switch (cmd) {
            case 'M': { 
                float x, y; ss >> x >> y;
                if (!currentPath->empty()) {
                    subPaths.push_back({});
                    currentPath = &subPaths.back();
                }
                currentX = x; currentY = y;
                startX = x; startY = y;
                currentPath->push_back({x, y});
                break;
            }
            case 'm': { 
                float dx, dy; ss >> dx >> dy;
                if (!currentPath->empty()) {
                    subPaths.push_back({});
                    currentPath = &subPaths.back();
                }
                currentX += dx; currentY += dy;
                startX = currentX; startY = currentY;
                currentPath->push_back({currentX, currentY});
                break;
            }
            case 'L': { 
                float x, y; ss >> x >> y;
                currentX = x; currentY = y;
                currentPath->push_back({x, y});
                break;
            }
            case 'l': { 
                float dx, dy; ss >> dx >> dy;
                currentX += dx; currentY += dy;
                currentPath->push_back({currentX, currentY});
                break;
            }
            case 'H': { 
                float x; ss >> x;
                currentX = x;
                currentPath->push_back({currentX, currentY});
                break;
            }
            case 'V': { 
                float y; ss >> y;
                currentY = y;
                currentPath->push_back({currentX, currentY});
                break;
            }
            case 'C': { 
                float x1, y1, x2, y2, x, y;
                ss >> x1 >> y1 >> x2 >> y2 >> x >> y;
                TessellateCubicBezier(currentX, currentY, x1, y1, x2, y2, x, y, *currentPath);
                currentX = x; currentY = y;
                break;
            }
            case 'c': { 
                float dx1, dy1, dx2, dy2, dx, dy;
                ss >> dx1 >> dy1 >> dx2 >> dy2 >> dx >> dy;
                TessellateCubicBezier(
                    currentX, currentY, 
                    currentX + dx1, currentY + dy1, 
                    currentX + dx2, currentY + dy2, 
                    currentX + dx, currentY + dy, *currentPath
                );
                currentX += dx; currentY += dy;
                break;
            }
            case 'Z': 
            case 'z': {
                if (std::abs(currentX - startX) > 1e-4 || std::abs(currentY - startY) > 1e-4) {
                    currentPath->push_back({startX, startY});
                    currentX = startX; currentY = startY;
                }
                break;
            }
            default:
                break;
        }
        
        while (ss.peek() == ',' || std::isspace(ss.peek())) ss.ignore();
    }
}

SvgShape SvgParser::CreateShape(const std::string& tagName, std::map<std::string, std::string>& attrs, Cursor& cursor)
{
    SvgShape shape;
    shape.color = 0xFF000000; 
    shape.strokeColor = 0x00000000; 
    shape.strokeWidth = 1.0f;
    // std::cout << "====================================================\n";
    // std::cout << "Parsing tag: " << tagName << std::endl;
    // std::cout << "Attributes:\n";
    // for(const auto& [key, value] : attrs)
    // {
    //     std::cout << "  " << key << " = " << value << std::endl;
    // }
    // std::cout << "====================================================\n";


    float globalOpacity = 1.0f;
    if (attrs.count("opacity")) globalOpacity = SafeStof(attrs["opacity"], 1.0f);
    bool fillIsNone = false;
    if (attrs.count("fill")) {
        shape.color = SafeParseColor(attrs["fill"], 0xFF000000);
    }
    float fillOp = globalOpacity; 
    if (attrs.count("fill-opacity")) fillOp *= SafeStof(attrs["fill-opacity"], 1.0f);
    shape.color = ApplyOpacity(shape.color, fillOp);
    bool strokeIsNone = true;
    if (attrs.count("stroke")) {
        shape.strokeColor = SafeParseColor(attrs["stroke"], 0x00000000);
    }
    float strokeOp = globalOpacity; 
    if (attrs.count("stroke-opacity")) strokeOp *= SafeStof(attrs["stroke-opacity"], 1.0f);
    shape.strokeOpacity = strokeOp;
    shape.strokeColor = ApplyOpacity(shape.strokeColor, strokeOp);
    if (attrs.count("stroke-width")) {
        shape.strokeWidth = SafeStof(attrs["stroke-width"], 1.0f);
    }
    if(tagName == "rect")
    {
        shape.type = Shape_Rect;

        shape.x = (attrs.find("x") != attrs.end()) ? SafeStof(attrs["x"]) : 0.0f;
        shape.y = (attrs.find("y") != attrs.end()) ? SafeStof(attrs["y"]) : 0.0f;

        if(attrs.find("width") == attrs.end() || attrs.find("height") == attrs.end())
        {
            cursor.ReportError("Missing 'width' or 'height' attribute for rect.", _errorMarkers);
            return shape;
        } else 
        {
            shape.w = SafeStof(attrs["width"]);
            shape.h = SafeStof(attrs["height"]);
        }
        
    }
    else if(tagName == "circle")
    {
        shape.type = Shape_Circle;
        shape.x = (attrs.find("cx") != attrs.end()) ? SafeStof(attrs["cx"]) : 360.0f;
        shape.y = (attrs.find("cy") != attrs.end()) ? SafeStof(attrs["cy"]) : 360.0f;
        
        if(attrs.find("r") == attrs.end())
        {
            cursor.ReportError("Missing 'r' attribute for circle.", _errorMarkers);
            return shape;
        }
        else
        {
            shape.r = SafeStof(attrs["r"]);
        }
    }
    else if(tagName == "line")
    {
        shape.type = Shape_Line;
        if(attrs.count("x1") && attrs.count("y1") && attrs.count("x2") && attrs.count("y2")) {
            shape.x = SafeStof(attrs["x1"]);
            shape.y = SafeStof(attrs["y1"]);
            shape.x2 = SafeStof(attrs["x2"]);
            shape.y2 = SafeStof(attrs["y2"]);
        } else {
             cursor.ReportError("Missing coordinates for line.", _errorMarkers);
             return shape;
        }
    }
    else if(tagName == "ellipse")
    {
        shape.type = Shape_Ellipse;
        shape.x = (attrs.count("cx")) ? SafeStof(attrs["cx"]) : 0.0f;
        shape.y = (attrs.count("cy")) ? SafeStof(attrs["cy"]) : 0.0f;
        if(attrs.count("rx") && attrs.count("ry")) {
             shape.w = SafeStof(attrs["rx"]);
             shape.h = SafeStof(attrs["ry"]);
        } else {
             cursor.ReportError("Missing rx/ry for ellipse.", _errorMarkers);
             return shape;
        }
    }
    else if (tagName == "polygon" || tagName == "polyline") {
        shape.type = (tagName == "polygon") ? Shape_Polygon : Shape_Polyline;
        if (attrs.count("points")) ParsePoints(attrs["points"], shape.points);
        if (tagName == "polyline" && !attrs.count("fill")) {
             shape.color = 0x00000000;
        }
    }
    else if (tagName == "path")
    {
        shape.type = Shape_Path; 
        if (attrs.count("d")) {
            ParsePathData(attrs["d"], shape.subPaths);
        }
        else cursor.ReportError("Missing 'd' attribute for path.", _errorMarkers);
    }
    else
    {
        cursor.ReportError("Unknown tag name: " + tagName, _errorMarkers);
    }
    shapes.push_back(shape);
    return shape;
}