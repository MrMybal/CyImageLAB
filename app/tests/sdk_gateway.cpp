#include <cytools/gateway.hpp>
#include <iostream>
#include <stdexcept>

using namespace cymcp;
void require(bool ok) { if (!ok) throw std::runtime_error("Gateway check failed"); }
template<class F> void rejected(F fn) {
    bool failed = false;
    try { fn(); } catch (const Error&) { failed = true; }
    require(failed);
}

int main(int argc, char** argv) {
    try {
        const std::string test = argc > 1 ? argv[1] : "discovery";
        CallContext owner; owner.principal = "owner";
        auto registry = std::make_shared<Registry>(Policy([](const auto& c, const auto&, const auto&) {
            return c.principal == "owner" ? Decision::allow : Decision::deny;
        }));
        int calls = 0, reads = 0;
        Operation op;
        op.name = "image.inspect";
        op.description = "Inspect an image and report forensic metadata and findings";
        op.input_schema = {{"type", "object"}, {"properties", {{"id", {{"type", "integer"}}}}},
                           {"required", Json::array({"id"})}, {"additionalProperties", false}};
        op.handler = [&](const Json& p, const CallContext& c) {
            c.cancellation.check(); ++calls;
            return Json{{"id", p.at("id")}, {"text", "private_payload_marker"}};
        };
        registry->add(op);
        op.name = "jobs.details";
        op.handler = [&](const Json&, const CallContext& c) -> Json {
            c.cancellation.check(); ++calls;
            return "before\nERROR first\nafter\nERROR second\ntail\nERROR third\n";
        };
        registry->add(op);
        const std::string document = "CyImageLab documentation\nmetadata guide\n";
        Resource resource;
        resource.uri = "app://cyimagelab/guide"; resource.name = "AI guide";
        resource.mime_type = "text/markdown"; resource.size = document.size();
        resource.read = [&](std::size_t offset, std::size_t length, const CallContext&) {
            ++reads; return document.substr(offset, length);
        };
        auto options = cytools::gateway_options({{"documentation", Json::array({
            {{"id", "ai"}, {"title", "AI guide"}, {"uri", resource.uri}, {"kind", "ai"}, {"format", "markdown"}},
            {{"id", "manual"}, {"title", "Manual"}, {"uri", "file:///manual/Documentation.html#/en/overview"},
             {"format", "cydoc"}}
        })}});
        if (test == "execute") options.code_mode = true;
        auto gateway = cytools::make_gateway(registry, options, {resource});
        auto invoke = [&](const std::string& name, const Json& args) {
            return gateway.tools->invoke(name, args, owner);
        };
        if (test == "discovery") {
            require(gateway.tools->describe().size() == 5);
            require(gateway.tools->describe().dump().find(resource.uri) == std::string::npos);
            const auto groups = invoke("cy_tools_search", {{"view", "categories"}});
            require(groups.at("total_functions") == 2 && groups.at("total_categories") == 2);
            const auto tools = invoke("cy_tools_search", {{"category", "image"}, {"query", "forensic"}}).at("tools");
            require(tools.size() == 1 && tools[0].at("name") == "image.inspect");
            require(!tools[0].contains("inputSchema"));
            require(invoke("cy_tools_describe", {{"name", "image.inspect"}}).contains("inputSchema"));
            require(invoke("cy_tools_call", {{"name", "image.inspect"}, {"arguments", {{"id", 7}}}}).at("id") == 7);
        } else if (test == "grep") {
            auto page = invoke("cy_tools_call", {{"name", "jobs.details"}, {"arguments", {{"id", 1}}},
                {"grep", {{"text", "error"}, {"ignore_case", true}, {"limit", 1}, {"context_lines", 1}}}});
            require(page.at("matches").size() == 1 && calls == 1);
            require(page["matches"][0].at("before").size() == 1 && page["matches"][0].at("after").size() == 1);
            const auto uri = page.at("resource").at("uri");
            int matches = 1;
            while (page.contains("nextCursor")) {
                page = invoke("cy_resources_grep", {{"uri", uri}, {"text", "error"}, {"ignore_case", true},
                    {"limit", 1}, {"context_lines", 1}, {"cursor", page.at("nextCursor")}});
                matches += static_cast<int>(page.at("matches").size());
            }
            require(matches == 3 && calls == 1);
            CallContext stranger; stranger.principal = "stranger";
            rejected([&] { gateway.resources->read(uri, stranger); });
        } else if (test == "documentation") {
            require(reads == 0);
            auto links = invoke("cy_tools_search", {{"view", "documentation"}});
            require(reads == 0 && links.at("total_documents") == 2);
            require(links["documentation"][0].at("readable") == true);
            require(links["documentation"][1].at("readable") == false);
            invoke("cy_resources_read", {{"uri", resource.uri}});
            require(reads > 0);
            auto disabled = cytools::make_gateway(registry, {});
            rejected([&] { disabled.tools->invoke("cy_tools_search", {{"view", "documentation"}}, owner); });
        } else if (test == "security") {
            rejected([&] { invoke("cy_tools_call", {{"name", "image.inspect"}, {"arguments", Json::object()}}); });
            CallContext stranger; stranger.principal = "stranger";
            rejected([&] { gateway.tools->invoke("cy_tools_call", {{"name", "image.inspect"}, {"arguments", {{"id", 1}}}}, stranger); });
            require(calls == 0);
            owner.cancellation.cancel();
            rejected([&] { invoke("cy_tools_call", {{"name", "image.inspect"}, {"arguments", {{"id", 1}}}}); });
            require(calls == 0);
        } else if (test == "execute") {
            const auto value = invoke("cy_tools_execute", {{"code",
                "const a = await tools.call('image.inspect', {id: input.id}); "
                "const b = await tools.call('image.inspect', {id: a.id + 1}); "
                "return {id: b.id, globals: [typeof process, typeof require]};"}, {"input", {{"id", 5}}}});
            require(value.at("calls") == 2 && value["result"].at("id") == 6);
            require(value["result"].at("globals") == Json::array({"undefined", "undefined"}));
            require(value.dump().find("private_payload_marker") == std::string::npos);
            const auto filtered = invoke("cy_tools_execute", {{"code",
                "const p = await tools.call('jobs.details', {id: 1}, "
                "{grep:{text:'ERROR',limit:1,context_lines:1}}); return p.matches;"}});
            require(filtered.at("calls") == 1 && filtered.at("result").size() == 1);
            require(filtered["result"][0].at("text") == "ERROR first");
            CallContext stranger; stranger.principal = "stranger";
            rejected([&] { gateway.tools->invoke("cy_tools_execute", {{"code",
                "return await tools.call('image.inspect', {id: 1});"}}, stranger); });
            require(calls == 3);
        } else if (test == "without-code") {
            rejected([&] { cytools::gateway_options({{"codeMode", true}}); });
            auto unavailable = options; unavailable.code_mode = true;
            rejected([&] { cytools::make_gateway(registry, unavailable); });
        } else throw std::runtime_error("Unknown check");
        std::cout << test << " passed\n";
    } catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
}
