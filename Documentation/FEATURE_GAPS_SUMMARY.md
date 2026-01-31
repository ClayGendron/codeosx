# CodeOSX Feature Gaps - Quick Reference
## Comparison with OpenCode Reference Implementation

**Last Updated**: January 16, 2026

---

## Executive Summary

CodeOSX currently implements **29% of OpenCode's core features** (13 of 45). The main gaps are in multi-provider support, advanced tooling, and configuration flexibility.

---

## Critical Gaps (P0 - Implement First)

### 1. Streaming Responses ⚡
**Current**: Blocking HTTP requests
**Need**: Server-Sent Events (SSE) streaming
**Impact**: User experience, real-time feedback
**Effort**: Medium (2-3 days)

### 2. Configuration System 🔧
**Current**: Environment variables only
**Need**: JSONC config files with hierarchy
**Impact**: Flexibility, agent customization
**Effort**: Medium (3-4 days)

### 3. Multi-Provider Support 🌐
**Current**: Anthropic only
**Need**: OpenAI, custom endpoints
**Impact**: User choice, vendor flexibility
**Effort**: Medium (4-5 days)

### 4. Enhanced Permissions 🔒
**Current**: Hardcoded dangerous commands
**Need**: Config-based wildcard rules
**Impact**: Safety, flexibility
**Effort**: Low (2-3 days)

### 5. Session Export/Import 💾
**Current**: Database only
**Need**: JSON file format
**Impact**: Sharing, backup
**Effort**: Low (1-2 days)

### 6. Git Integration 📦
**Current**: None
**Need**: Status, diff, commit
**Impact**: Developer workflow
**Effort**: Low (2-3 days)

### 7. Tool Improvements 🛠️
**Current**: 11 basic tools
**Need**: Multi-edit, webfetch, truncation
**Impact**: Capability, usability
**Effort**: Medium (3-4 days)

**Total P0 Effort**: 17-24 days (3-4 weeks)

---

## Important Gaps (P1 - Second Phase)

8. Enhanced UI (command palette, themes)
9. Stats & tracking (API usage, costs)
10. Advanced session features (compaction, search)
11. Additional tools (websearch, batch)
12. HTTP server mode (headless operation)

**Total P1 Effort**: 20-25 days (4-5 weeks)

---

## Nice-to-Have (P2 - Future)

13. Plugin system (shared libraries)
14. Simplified LSP (symbol lookup)
15. GitHub integration (PR management)

**Total P2 Effort**: 15-20 days (3-4 weeks)

---

## Features NOT Feasible in C89

- Full TUI with SolidJS (requires JavaScript)
- NPM-based plugins (requires Node.js)
- Full MCP v1 client (too complex)
- Full LSP client (too complex)
- mDNS discovery (complex networking)
- WebSocket support (complex protocol)

**Alternative Approaches**:
- TUI: Use ncurses for basic command palette
- Plugins: Use shared libraries (.so/.dylib)
- MCP/LSP: Simplified versions only
- mDNS: Skip, use manual config

---

## Feature Coverage Comparison

| Area | OpenCode | CodeOSX | Target | Gap |
|------|----------|---------|--------|-----|
| Core CLI | 100% | 80% | 90% | 10% |
| Tools | 26 tools | 11 tools | 20 tools | 9 tools |
| Providers | 17 | 1 | 3 | 2 |
| Config | 6 levels | 1 level | 3 levels | 2 levels |
| Sessions | 12 features | 6 features | 10 features | 4 features |
| Git | Full | None | Basic | 100% |
| Streaming | Yes | No | Yes | 100% |

---

## Implementation Timeline

### Phase 1: Critical Features (Weeks 1-4)
- Week 1: Streaming + Config
- Week 2: Multi-provider
- Week 3: Permissions + Export
- Week 4: Git + Tools

### Phase 2: Important Features (Weeks 5-8)
- Week 5: UI + Stats
- Week 6: Sessions
- Week 7-8: Server mode

### Phase 3: Future Features (Weeks 9-12)
- Week 9-10: Plugins
- Week 10-11: LSP
- Week 11-12: GitHub

**Total Timeline**: 12 weeks to full feature parity

---

## Quick Wins (< 3 days each)

1. ✅ Session export to JSON (1 day)
2. ✅ Session import from file (1 day)
3. ✅ Git repository detection (1 day)
4. ✅ Git status/diff commands (1 day)
5. ✅ Stats tracking (2 days)
6. ✅ Theme system (2 days)
7. ✅ Enhanced help system (1 day)

---

## Biggest Missing Features

1. **Streaming** - No real-time feedback
2. **Multi-provider** - Locked to Anthropic
3. **Config files** - No project-specific settings
4. **Git integration** - Can't commit or check status
5. **webfetch** - Can't fetch web content
6. **Permission wildcards** - Inflexible safety rules
7. **Session export** - Can't share sessions

---

## Code Size Impact

| Feature | Estimated LOC | Binary Impact |
|---------|---------------|---------------|
| Streaming | 500 | +20KB |
| Config system | 800 | +30KB |
| Multi-provider | 1200 | +50KB |
| Git integration | 400 | +15KB |
| webfetch | 600 | +25KB |
| Permissions | 300 | +10KB |
| Export/import | 400 | +15KB |
| **Total P0** | **4200** | **+165KB** |
| **Total All** | **~10000** | **+400KB** |

**Current**: 1.2MB
**After P0**: ~1.4MB
**After All**: ~1.6MB

---

## Success Criteria

### Phase 1 Complete When:
- ✅ Streaming responses work
- ✅ Can use OpenAI models
- ✅ Config files load correctly
- ✅ Can commit changes via Git
- ✅ Sessions can be exported/imported
- ✅ Permissions use wildcards

### Phase 2 Complete When:
- ✅ Command palette works
- ✅ Stats tracking shows usage
- ✅ HTTP server mode runs
- ✅ websearch tool works

### Phase 3 Complete When:
- ✅ Plugins can be loaded
- ✅ Basic LSP queries work
- ✅ Can checkout GitHub PRs

---

## Testing Requirements

For each feature:
1. ✅ Unit test in tests/
2. ✅ Manual test on macOS ARM64
3. ✅ C89 compliance check
4. ✅ Documentation updated
5. ⏳ Test on vintage Mac OS X (when hardware available)

---

## Next Actions

1. **Review roadmap** - Validate priorities
2. **Start P0 implementation** - Begin with streaming
3. **Create feature branches** - One per major feature
4. **Update PROGRESS.md** - Track daily progress
5. **Document decisions** - Update DECISIONS.md

---

## Resources

- **Full Roadmap**: `FEATURE_PARITY_ROADMAP.md`
- **Architecture**: `CODEOSX_ARCHITECTURE.md`
- **Progress**: `PROGRESS.md`
- **Decisions**: `DECISIONS.md`

---

*For detailed implementation guides, see FEATURE_PARITY_ROADMAP.md*
