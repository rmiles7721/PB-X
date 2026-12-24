/*
 * template.hpp - PB-X web pages: HTML files with {{name}} fields (as Mustache)
 *
 *   {{name}}              the value, made safe for HTML
 *   {{{name}}}            the value as it is (HTML)
 *   {{#name}} .. {{/name}}  once for every line of a list, or once when the
 *                         value isn't empty
 *   {{^name}} .. {{/name}}  only when the list or value is empty
 *   {{>file}}             another page file put in here
 *   {{! remark }}
 */
#pragma once
#include <functional>
#include <map>
#include <string>
#include <vector>

struct Vars
{
   std::map<std::string, std::string> v;
   std::map<std::string, std::vector<Vars>> lists;
   std::string& operator[](const std::string& k) { return v[k]; }
   Vars& add(const std::string& list) { lists[list].push_back(Vars()); return lists[list].back(); }
};

std::string template_fill(const std::string& text, const Vars& vars, const std::function<std::string(const std::string&)>& file);
