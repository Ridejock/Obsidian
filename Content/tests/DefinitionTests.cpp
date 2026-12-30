// SPDX-License-Identifier: GPL-2.0-or-later
// Copyright (C) 2026 Ervin Ashley

#include "Test.h"

#include <Content/Definitions.h>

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
