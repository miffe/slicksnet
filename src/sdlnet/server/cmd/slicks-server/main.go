// Command slicks-server is the master/game server of Slicks 'N' Slide: web site, WebRTC bridge,
// STUN, lobby and frame authority in one binary.
package main

import (
	"context"
	"errors"
	"flag"
	"fmt"
	"log/slog"
	"net"
	"net/http"
	"os"
	"os/signal"
	"path/filepath"
	"syscall"
	"time"

	"slicksnet/internal/authority"
	"slicksnet/internal/server"
	"slicksnet/internal/web"
)

// version is set by build.sh (-ldflags -X main.version=...).
var version = "dev (not built with build.sh)"

func main() {
	httpAddr := flag.String("http", ":8080", "HTTP listen address (behind a reverse proxy)")
	udpAddr := flag.String("udp", ":27651", "UDP listen address (game protocol, STUN and WebRTC)")
	name := flag.String("name", "Slicks master server", "server name")
	publicIP := flag.String("public-ip", "", "public IPv4 or host name to advertise in WebRTC ICE candidates (behind NAT); a host name is resolved periodically")
	refresh := flag.Duration("public-ip-refresh", 5*time.Minute, "how often a -public-ip host name is resolved again")
	www := flag.String("www", "", "web site directory (default: www next to the executable; built by dist_server.sh, read on each request)")
	verbose := flag.Bool("v", false, "debug logging")
	showVersion := flag.Bool("version", false, "print the version and exit")
	flag.Parse()
	if *showVersion {
		fmt.Println("slicks-server", version)
		return
	}

	lvl := slog.LevelInfo
	if *verbose {
		lvl = slog.LevelDebug
	}
	log := slog.New(slog.NewTextHandler(os.Stderr, &slog.HandlerOptions{Level: lvl}))
	if err := run(log, *httpAddr, *udpAddr, *name, *publicIP, *refresh, *www); err != nil {
		log.Error("fatal", "err", err)
		os.Exit(1)
	}
}

func run(log *slog.Logger, httpAddr, udpAddr, name, publicIP string, refresh time.Duration, www string) error {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	// -public-ip may be a host name (e.g. a dynamic DNS name): resolve it now and again periodically
	publicHost := ""
	if publicIP != "" && net.ParseIP(publicIP) == nil {
		publicHost = publicIP
		ip, err := resolveIPv4(ctx, publicHost)
		if err != nil {
			log.Warn("can't resolve -public-ip; WebRTC advertises the local addresses until it resolves",
				"host", publicHost, "err", err)
		} else {
			log.Info("public ip", "host", publicHost, "ip", ip)
		}
		publicIP = ip
	}

	data := web.EmbeddedData()
	if !data.Valid {
		log.Warn("no embedded game data: HELLO/MATCH validation disabled (build with server/build.sh)")
	}
	srv, err := server.New(server.Config{UDPAddr: udpAddr, PublicIP: publicIP, Logger: log, Auth: authority.Config{Data: data}})
	if err != nil {
		return err
	}
	if www == "" {
		www = exeDir("www")
	}
	site, ok := web.Site(www)
	if ok {
		log.Info("serving the web site", "dir", www)
	} else {
		log.Warn("no web site directory: serving a placeholder page", "dir", www)
	}
	hs := &http.Server{Addr: httpAddr, ReadHeaderTimeout: 10 * time.Second, Handler: web.Handler(web.Config{
		Site: site, Name: name, Games: srv.Lobby, RTC: srv.RTC, Logger: log})}

	if publicHost != "" && refresh > 0 {
		go func() {
			current := publicIP
			t := time.NewTicker(refresh)
			defer t.Stop()
			for {
				select {
				case <-ctx.Done():
					return
				case <-t.C:
				}
				ip, err := resolveIPv4(ctx, publicHost)
				if err != nil {
					log.Warn("can't resolve -public-ip, keeping the old address", "host", publicHost, "err", err)
					continue
				}
				if ip != current {
					log.Info("public ip changed", "host", publicHost, "old", current, "new", ip)
					srv.RTC.SetPublicIP(ip)
					current = ip
				}
			}
		}()
	}

	done := make(chan struct{})
	go func() { srv.Run(ctx); close(done) }()
	errc := make(chan error, 1)
	go func() { errc <- hs.ListenAndServe() }()
	log.Info("slicks-server running", "version", version, "name", name, "http", httpAddr, "udp", srv.Addr().String())

	select {
	case <-ctx.Done():
	case err := <-errc:
		stop()
		<-done
		return err
	}
	log.Info("shutting down")
	sctx, cancel := context.WithTimeout(context.Background(), 5*time.Second)
	defer cancel()
	if err := hs.Shutdown(sctx); err != nil && !errors.Is(err, http.ErrServerClosed) {
		log.Warn("http shutdown", "err", err)
	}
	<-done
	return nil
}

// resolveIPv4 returns the first IPv4 address of host.
func resolveIPv4(ctx context.Context, host string) (string, error) {
	ctx, cancel := context.WithTimeout(ctx, 10*time.Second)
	defer cancel()
	ips, err := net.DefaultResolver.LookupIP(ctx, "ip4", host)
	if err != nil {
		return "", err
	}
	if len(ips) == 0 {
		return "", fmt.Errorf("no IPv4 address for %s", host)
	}
	return ips[0].String(), nil
}

// exeDir returns name inside the directory of the running executable (symlinks resolved).
func exeDir(name string) string {
	exe, err := os.Executable()
	if err != nil {
		return name
	}
	if real, err := filepath.EvalSymlinks(exe); err == nil {
		exe = real
	}
	return filepath.Join(filepath.Dir(exe), name)
}
