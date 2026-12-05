// Command slicks-server is the master/game server of Slicks 'N' Slide: web site, WebRTC bridge,
// STUN, lobby and frame authority in one binary.
package main

import (
	"context"
	"errors"
	"flag"
	"log/slog"
	"net/http"
	"os"
	"os/signal"
	"syscall"
	"time"

	"slicksnet/internal/authority"
	"slicksnet/internal/server"
	"slicksnet/internal/web"
)

func main() {
	httpAddr := flag.String("http", ":8080", "HTTP listen address (behind a reverse proxy)")
	udpAddr := flag.String("udp", ":27651", "UDP listen address (game protocol, STUN and WebRTC)")
	name := flag.String("name", "Slicks master server", "server name")
	publicIP := flag.String("public-ip", "", "public IPv4 to advertise in WebRTC ICE candidates (behind NAT)")
	www := flag.String("www", "", "serve the site from this directory instead of the embedded one")
	verbose := flag.Bool("v", false, "debug logging")
	flag.Parse()

	lvl := slog.LevelInfo
	if *verbose {
		lvl = slog.LevelDebug
	}
	log := slog.New(slog.NewTextHandler(os.Stderr, &slog.HandlerOptions{Level: lvl}))
	if err := run(log, *httpAddr, *udpAddr, *name, *publicIP, *www); err != nil {
		log.Error("fatal", "err", err)
		os.Exit(1)
	}
}

func run(log *slog.Logger, httpAddr, udpAddr, name, publicIP, www string) error {
	ctx, stop := signal.NotifyContext(context.Background(), os.Interrupt, syscall.SIGTERM)
	defer stop()

	data := web.EmbeddedData()
	if !data.Valid {
		log.Warn("no embedded game data: HELLO/MATCH validation disabled (build with server/build.sh)")
	}
	srv, err := server.New(server.Config{UDPAddr: udpAddr, PublicIP: publicIP, Logger: log, Auth: authority.Config{Data: data}})
	if err != nil {
		return err
	}
	site, ok := web.Site(www)
	if !ok {
		log.Warn("no embedded web site: serving a placeholder page")
	}
	hs := &http.Server{Addr: httpAddr, ReadHeaderTimeout: 10 * time.Second, Handler: web.Handler(web.Config{
		Site: site, Name: name, Games: srv.Lobby, RTC: srv.RTC, Logger: log})}

	done := make(chan struct{})
	go func() { srv.Run(ctx); close(done) }()
	errc := make(chan error, 1)
	go func() { errc <- hs.ListenAndServe() }()
	log.Info("slicks-server running", "name", name, "http", httpAddr, "udp", srv.Addr().String())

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
