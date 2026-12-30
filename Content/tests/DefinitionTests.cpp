// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <Content/Definitions.h>

#include <string>

TEST(ValidDefinitionLoads)
{
    const Content::LoadResult result_ = Content::loadDefinitionsText(R"({
        "schema_version": 1,
        "id": "industrial_lamp",
        "components": {
            "collider": { "radius": 12.0, "height": 48.0, "solid": true },
            "motion": { "gravity": true },
            "visual": { "sprite": "industrial_lamp", "animation": "idle", "full_bright": true }
        }
    })");
    CHECK(result_.ok);
    CHECK_EQ(result_.definitions.size(), 1u);
    CHECK(result_.definitions.findId("industrial_lamp").has_value());
}

TEST(MalformedDefinitionsAreRejected)
{
    const char* cases_[] = {
        R"({ "id": "x", "components": {} })",
        R"({ "schema_version": 2, "id": "x" })",
        R"({ "schema_version": 1, "id": "x", "extra": 1 })",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": "no", "height": 1 } } })",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": -4, "height": 8, "solid": true } } })",
        R"({ "schema_version": 1, "id": "x", "components": { "unknown": {} } })",
        R"({ "schema_version": 1, "id": "x" } trailing)",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": NaN, "height": 8 } } })",
        R"({ "schema_version": 1, "id": "x", "components": { "collider": { "radius": Inf, "height": 8 } } })",
        R"([{ "schema_version": 1, "id": "dup" }, { "schema_version": 1, "id": "dup" }])",
    };
    for (const char* text_ : cases_) {
        const Content::LoadResult result_ = Content::loadDefinitionsText(text_);
        CHECK(!result_.ok);
        CHECK(!result_.diagnostics.empty());
    }
}

TEST(NestingDepthIsRejectedWithoutOverflow)
{
    auto nest_ = [](int depth) {
        std::string text_;
        text_.reserve(static_cast<std::size_t>(depth) * 2u + 64u);
        for (int i_ = 0; i_ < depth; ++i_) {
            text_.push_back('[');
        }
        text_ += "{\"schema_version\":1,\"id\":\"x\"}";
        for (int i_ = 0; i_ < depth; ++i_) {
            text_.push_back(']');
        }
        return text_;
    };
    const Content::LoadResult deep_ = Content::loadDefinitionsText(nest_(65));
    CHECK(!deep_.ok);
    CHECK(!deep_.diagnostics.empty());
    const Content::LoadResult huge_ = Content::loadDefinitionsText(nest_(50000));
    CHECK(!huge_.ok);
    CHECK(!huge_.diagnostics.empty());
}

TEST(NonIntegralAndOutOfRangeCountsAreRejected)
{
    const Content::LoadResult frac_ = Content::loadDefinitionsText(
        R"({ "schema_version": 1, "id": "x", "components": { "visual": { "sprite": "LAMP", "ticks_per_frame": 1.5 } } })");
    CHECK(!frac_.ok);
    const Content::LoadResult huge_ = Content::loadDefinitionsText(
        R"({ "schema_version": 1, "id": "x", "components": { "lifetime": { "ticks": 1e30 } } })");
    CHECK(!huge_.ok);
}

TEST(UnicodeEscapesAndStrictWhitespace)
{
    const Content::LoadResult unicode_ = Content::loadDefinitionsText(
        "{ \"schema_version\": 1, \"id\": \"lamp_\\u0041\", \"components\": { \"visual\": { \"sprite\": \"LAMP\" } } }");
    CHECK(unicode_.ok);
    CHECK(unicode_.definitions.findId("lamp_A").has_value());
    std::string vt_ = "{ \"schema_version\": 1, \"id\": \"x\" }";
    vt_.insert(1, 1, '\v');
    const Content::LoadResult badSpace_ = Content::loadDefinitionsText(vt_);
    CHECK(!badSpace_.ok);
}
