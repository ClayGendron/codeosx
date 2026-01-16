/*
 * CodeOSX - Claude CLI for Mac OS X
 * conversation.h - Conversation persistence
 *
 * Copyright (c) 2024
 * SPDX-License-Identifier: MIT
 */

#ifndef COSX_CONVERSATION_H
#define COSX_CONVERSATION_H

#include "agent.h"

/* Directory name for conversation storage */
#define CODEOSX_DIR ".codeosx"

/*
 * Initialize conversation storage
 * Creates .codeosx directory if it doesn't exist
 * Generates a unique conversation ID
 * Returns COSX_OK on success
 */
int conversation_init(void);

/*
 * Save conversation state to JSON file
 * Should be called after each agent pass
 * Returns COSX_OK on success
 */
int conversation_save(agent_t *agent);

/*
 * Get the current conversation ID
 * Returns NULL if not initialized
 */
const char *conversation_get_id(void);

/*
 * Get the path to the .codeosx directory
 * Returns NULL if not initialized
 */
const char *conversation_get_dir(void);

/*
 * Clean up (remove) the .codeosx directory and all conversations
 * Returns COSX_OK on success
 */
int conversation_clean(void);

/*
 * Cleanup conversation module
 */
void conversation_cleanup(void);

#endif /* COSX_CONVERSATION_H */
