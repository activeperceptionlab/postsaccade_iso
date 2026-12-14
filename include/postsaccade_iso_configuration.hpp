//
// Copyright (c) 2017-2020 Santini Designs. All rights reserved.
//

#pragma once

#include <basic/types.hpp>

#include <eye/protocol.hpp>

namespace user_tasks::postsaccade_iso {

/**
 * The welcome banner configuration class is configuration class for the welcome banner task.
 */
struct postsaccade_isoConfiguration : public eye::protocol::EyerisTaskConfiguration
{
    using ptr_t = std::shared_ptr<postsaccade_isoConfiguration>;  ///< Pointer type definition for the class

    /**
     * @brief Static factory.
     *
     * @param[in] other Pointer to another JSON object that defines the initial schema of this one.
     *
     * @return Pointer to a new class instance
     */
    [[maybe_unused]]
    static ptr_t factory_ptr(const basic::types::JSON::sptr_t& other)
    {
        return std::make_shared<postsaccade_isoConfiguration>(other);
    }

    /**
     * @brief Constructor that instantiate the configuration from the prototype, but then let set the values
     * also based on the parent configuration.
     *
     * @param[in] other Pointer to a JsonObject used to initialize the configuration
     */
    explicit postsaccade_isoConfiguration(basic::types::JSON::sptr_t other) :
        EyerisTaskConfiguration(other)
    {
        // Nothing to do
    }
};

}  // namespace user_tasks::postsaccade_iso
