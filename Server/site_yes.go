//go:build web

package main

import (
	"embed"
	"io/fs"
)

// Built by Scripts/BuildWeb.sh
//
//go:embed all:site
var siteFiles embed.FS

func site() fs.FS { f, _ := fs.Sub(siteFiles, "site"); return f }
