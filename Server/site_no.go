//go:build !web

package main

import "io/fs"

// The server the game starts by itself has no web page in it. Build with -tags web for one that has.
func site() fs.FS { return nil }
