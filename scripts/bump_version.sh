#!/bin/sh
# bump_version.sh - Update version across all source files
# Usage: ./scripts/bump_version.sh <new_version>
# Example: ./scripts/bump_version.sh 0.0.2

set -e

if [ -z "$1" ]; then
    echo "Usage: $0 <new_version>"
    echo "Example: $0 0.0.2"
    echo ""
    # Show current version from Makefile
    current=$(grep '^VERSION = ' Makefile | sed 's/VERSION = //')
    echo "Current version: $current"
    exit 1
fi

NEW_VERSION="$1"

# Validate format (digits and dots only)
case "$NEW_VERSION" in
    *[!0-9.]*)
        echo "Error: version must contain only digits and dots (e.g. 0.0.2)"
        exit 1
        ;;
esac

# Get current version
OLD_VERSION=$(grep '^VERSION = ' Makefile | sed 's/VERSION = //')
echo "Bumping version: $OLD_VERSION -> $NEW_VERSION"

# Update Makefile
sed "s/^VERSION = .*/VERSION = $NEW_VERSION/" Makefile > Makefile.tmp
mv Makefile.tmp Makefile

# Update src/main.c
sed "s/#define CODEOSX_VERSION \".*\"/#define CODEOSX_VERSION \"$NEW_VERSION\"/" src/main.c > src/main.c.tmp
mv src/main.c.tmp src/main.c

# Update src/ui/ui_logo.c
sed "s/CodeOSX v[0-9][0-9.a-z-]*/CodeOSX v$NEW_VERSION/" src/ui/ui_logo.c > src/ui/ui_logo.c.tmp
mv src/ui/ui_logo.c.tmp src/ui/ui_logo.c

echo "Updated:"
echo "  Makefile"
echo "  src/main.c"
echo "  src/ui/ui_logo.c"
echo ""
echo "Version is now $NEW_VERSION"
