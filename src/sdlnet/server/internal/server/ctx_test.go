package server

import "context"

func cancelCtx() (context.Context, context.CancelFunc) {
	return context.WithCancel(context.Background())
}
